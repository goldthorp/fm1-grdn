// SPDX-License-Identifier: MPL-2.0
// The standalone garden UI in Chrome (no npm dependencies); set CHROME_BIN if Chrome is not on PATH.
import assert from "node:assert/strict";
import fs from "node:fs";
import http from "node:http";
import os from "node:os";
import path from "node:path";
import { spawn } from "node:child_process";

const dir = path.resolve(process.argv[2] || "app/build/app");
const profile = fs.mkdtempSync(path.join(os.tmpdir(), "grdn-web-"));
const types = { ".html": "text/html", ".js": "text/javascript", ".wasm": "application/wasm", ".webmanifest": "application/manifest+json", ".svg": "image/svg+xml", ".png": "image/png" };
const server = http.createServer((req, res) => {
  const name = new URL(req.url, "http://localhost").pathname === "/" ? "index.html" : new URL(req.url, "http://localhost").pathname.slice(1);
  const file = path.resolve(dir, name);
  if (!file.startsWith(dir + path.sep) || !fs.existsSync(file)) { res.writeHead(404); res.end(); return; }
  res.writeHead(200, { "Content-Type": types[path.extname(file)] || "application/octet-stream" });
  fs.createReadStream(file).pipe(res);
});
await new Promise((resolve) => server.listen(0, "127.0.0.1", resolve));
const candidates = [process.env.CHROME_BIN, "google-chrome", "google-chrome-stable", "/opt/google/chrome/chrome", "chromium", "chromium-browser"].filter(Boolean);
let chrome, browserPort, browserProfile;
const diagnostics = [];
let ws;
const delay = (n) => new Promise((resolve) => setTimeout(resolve, n));
async function wait(fn, timeout = 8000) {
  const start = Date.now();
  while (Date.now() - start < timeout) {
    try { const result = await fn(); if (result) return result; } catch {}
    await delay(100);
  }
  throw new Error("Timed out waiting for browser");
}
for (const [i, bin] of candidates.entries()) {
  browserProfile = path.join(profile, String(i));
  fs.mkdirSync(browserProfile);
  const proc = spawn(bin, ["--headless", "--no-sandbox", "--no-proxy-server", "--disable-gpu", "--no-first-run", "--no-default-browser-check", "--disable-background-networking", "--host-resolver-rules=MAP grdn.test 127.0.0.1", "--disable-dev-shm-usage", "--disable-background-timer-throttling", "--autoplay-policy=no-user-gesture-required", "--remote-debugging-address=127.0.0.1", "--remote-debugging-port=0", `--user-data-dir=${browserProfile}`, "about:blank"], { stdio: ["ignore", "ignore", "pipe"] });
  let stderr = "", exited = false;
  proc.stderr?.on("data", (data) => { stderr += data.toString(); });
  proc.on("error", (err) => { exited = true; stderr += err.message; });
  proc.on("exit", () => { exited = true; });
  const start = Date.now();
  while (!exited && Date.now() - start < 5000) {
    try { browserPort = fs.readFileSync(path.join(browserProfile, "DevToolsActivePort"), "utf8").split("\n")[0]; } catch {}
    if (browserPort) break;
    await delay(100);
  }
  if (browserPort) { chrome = proc; break; }
  diagnostics.push(`${bin}: ${stderr.trim() || "did not open a debugging port"}`);
  if (!exited) proc.kill();
}
assert.ok(chrome, `Chrome is required (set CHROME_BIN).\n${diagnostics.join("\n")}`);
try {
  const port = browserPort;
  const page = await wait(async () => (await (await fetch(`http://127.0.0.1:${port}/json/list`)).json()).find((x) => x.type === "page"));
  ws = new WebSocket(page.webSocketDebuggerUrl);
  await new Promise((resolve, reject) => { ws.onopen = resolve; ws.onerror = reject; });
  let id = 0;
  const pending = new Map();
  ws.onmessage = (event) => {
    const m = JSON.parse(event.data), p = pending.get(m.id);
    if (p) { pending.delete(m.id); m.error ? p.reject(new Error(m.error.message)) : p.resolve(m.result); }
  };
  const cmd = (method, params = {}) => new Promise((resolve, reject) => {
    const n = ++id; pending.set(n, { resolve, reject }); ws.send(JSON.stringify({ id: n, method, params }));
  });
  const evaluate = async (expression) => {
    const result = await cmd("Runtime.evaluate", { expression, returnByValue: true, awaitPromise: true });
    if (result.exceptionDetails) throw new Error(result.exceptionDetails.exception?.description || result.exceptionDetails.text);
    return result.result.value;
  };
  await cmd("Page.enable");
  await cmd("Emulation.setDeviceMetricsOverride", { width: 390, height: 844, deviceScaleFactor: 2, mobile: true });
  await cmd("Page.navigate", { url: `http://127.0.0.1:${server.address().port}/` });
  await wait(() => evaluate(`document.querySelectorAll("#tracks button").length === 16 && document.querySelectorAll("#right details").length === 7`));
  assert.equal(await evaluate(`document.documentElement.scrollWidth <= innerWidth`), true, "no horizontal page overflow");
  assert.equal(await evaluate(`document.documentElement.scrollHeight <= innerHeight`), true, "no vertical page scrolling");
  assert.equal(await evaluate(`document.querySelector("#display").getBoundingClientRect().width > 340`), true, "garden fits the phone");
  assert.equal(await evaluate(`document.querySelector("#display").getBoundingClientRect().height === innerHeight`), true, "garden fills the phone");
  assert.equal(await evaluate(`document.querySelector("#ring").width > 700 && artScale > 3`), true, "original art scales to device resolution");
  assert.equal(await evaluate(`document.querySelector("#right details").open`), false, "mobile controls start collapsed");
  assert.equal(await evaluate(`document.querySelector("#scenePiece").textContent`), "Garden");
  assert.equal(await evaluate(`getComputedStyle(document.querySelector("#tracks")).display`), "none", "piece list is replaced by a dropdown");
  assert.equal(await evaluate(`getComputedStyle(document.querySelector("#pieceSelect")).display`), "inline-block", "piece dropdown is visible");
  assert.equal(await evaluate(`getComputedStyle(document.querySelector("#theme")).display`), "none", "theme button is hidden on mobile");
  assert.equal(await evaluate(`Array.from(document.querySelector("canvas").getContext("2d").getImageData(Math.round(100 * artScale), Math.round(162 * artScale + artOffset), 1, 1).data).join(",")`), "24,62,81,255", "original pond is drawn");
  assert.equal(await evaluate(`Array.from(document.querySelector("canvas").getContext("2d").getImageData(Math.round(80 * artScale), Math.round(180 * artScale + artOffset), 1, 1).data).join(",")`), "40,83,54,255", "pond has no color-changing border");
  await evaluate(`document.querySelector("#theme").click()`);
  assert.equal(await evaluate(`document.documentElement.dataset.theme`), "light");
  assert.equal(await evaluate(`getComputedStyle(document.documentElement).colorScheme`), "dark", "mobile forces dark mode even with a saved light theme");
  assert.equal(await evaluate(`getComputedStyle(document.documentElement).getPropertyValue("--field").trim()`), "#20343a", "mobile controls use dark surfaces");
  assert.equal(await evaluate(`Array.from(document.querySelector("canvas").getContext("2d").getImageData(Math.round(100 * artScale), Math.round(162 * artScale + artOffset), 1, 1).data).join(",")`), "24,62,81,255", "theme does not recolor garden");
  await evaluate(`document.querySelector("#pieceSelect").value = "8"; document.querySelector("#pieceSelect").dispatchEvent(new Event("change"))`);
  assert.equal(await evaluate(`document.querySelector("#scenePiece").textContent`), "Moonlit");
  await evaluate(`document.querySelector("#menuToggle").click()`);
  assert.equal(await evaluate(`document.querySelector("#menuToggle").textContent`), "Main");
  assert.equal(await evaluate(`document.querySelector("#right details").open`), true);
  await evaluate(`document.querySelector("#menuNext").click(); document.querySelector("#colour").value = "1"; document.querySelector("#colour").dispatchEvent(new Event("change"))`);
  assert.equal(await evaluate(`document.querySelector("#colour").value`), "1");
  assert.equal(await evaluate(`getComputedStyle(document.querySelector("#colour")).backgroundColor`), "rgb(32, 52, 58)", "menu dropdowns keep a dark background");
  assert.equal(await evaluate(`getComputedStyle(document.querySelector("#colour")).color`), "rgb(246, 239, 205)", "menu dropdown text stays readable");
  await evaluate(`document.querySelector("#menuNext").click()`);
  assert.equal(await evaluate(`getComputedStyle(document.querySelector("#octDn")).backgroundColor`), "rgb(32, 52, 58)", "menu buttons keep a dark background");
  assert.equal(await evaluate(`getComputedStyle(document.querySelector("#octDn")).color`), "rgb(246, 239, 205)", "menu button text stays readable");
  await evaluate(`document.querySelector("#menuPrev").click()`);
  await evaluate(`document.querySelector("#menuPrev").click()`);
  assert.equal(await evaluate(`document.querySelector("#menuToggle").textContent`), "Main");
  await evaluate(`document.querySelector("#display").dispatchEvent(new TouchEvent("touchstart", { bubbles: true, touches: [new Touch({ identifier: 1, target: document.querySelector("#display"), clientX: 290, clientY: 300 })] })); document.querySelector("#display").dispatchEvent(new TouchEvent("touchend", { bubbles: true, changedTouches: [new Touch({ identifier: 1, target: document.querySelector("#display"), clientX: 80, clientY: 300 })] }))`);
  assert.equal(await evaluate(`document.querySelector("#menuToggle").textContent`), "Pad", "swipe opens next menu");
  await evaluate(`document.querySelector("#keyboardToggle").click()`);
  assert.equal(await evaluate(`document.querySelector("#mobileKeysWrap").hidden`), false);
  assert.equal(await evaluate(`document.querySelectorAll("#mobileKeys button").length`), 12);
  assert.equal(await evaluate(`document.querySelector("#menuToggle").getAttribute("aria-expanded")`), "false", "keyboard closes menu");
  await evaluate(`document.querySelector("#mobileKeys [data-note='2']").click()`);
  assert.equal(await evaluate(`document.querySelector("#mobileKeys [data-note='2']").getAttribute("aria-pressed")`), "false");
  await evaluate(`document.querySelector("#mobileKeys [data-note='2']").click(); document.querySelector("#keyboardToggle").click()`);
  assert.equal(await evaluate(`document.querySelector("#mobileKeysWrap").hidden`), true);
  await evaluate(`document.querySelector("#menuNext").click()`);
  assert.equal(await evaluate(`document.querySelector("#menuToggle").textContent`), "Main");
  await evaluate(`document.querySelector("#menuToggle").click()`);
  await evaluate(`document.querySelector("#go").click()`);
  await wait(() => evaluate(`document.querySelector("#go").hidden && document.querySelector("#sceneStatus").textContent === "Growing"`));
  assert.equal(await evaluate(`node instanceof AudioWorkletNode`), true, "AudioWorklet is used in secure contexts");
  await wait(() => evaluate(`document.querySelector("#ring").getAttribute("aria-label").includes("The chord is")`));
  assert.equal(await evaluate(`document.querySelector("#sceneChord").textContent.length > 0`), true, "chord is HTML rather than canvas text");
  await evaluate(`document.querySelector("#freeze").click()`);
  assert.equal(await evaluate(`document.querySelector("#sceneStatus").textContent`), "Frozen");
  await evaluate(`document.querySelector("#play").click()`);
  assert.equal(await evaluate(`document.querySelector("#play").textContent`), "Play");
  await evaluate(`document.querySelector("#sleep").value = "15"; document.querySelector("#sleep").dispatchEvent(new Event("change"))`);
  assert.equal(await evaluate(`sleepAt > Date.now()`), true);
  await evaluate(`setSleep(0)`);
  assert.equal(await evaluate(`sleepAt`), 0);
  await evaluate(`document.querySelector("#menuPrev").click()`);
  assert.equal(await evaluate(`document.querySelector("#menuToggle").textContent`), "Setup");
  assert.equal(await evaluate(`getComputedStyle(document.querySelector("#foot")).display`), "block");
  await evaluate(`document.querySelector("#menuToggle").click()`);
  await cmd("Emulation.setDeviceMetricsOverride", { width: 320, height: 568, deviceScaleFactor: 2, mobile: true });
  assert.equal(await evaluate(`document.documentElement.scrollHeight <= innerHeight && (() => { for (let i=0;i<8;i++) { showMenu(i); const el = i===7 ? document.querySelector("#foot") : document.querySelector("#right"); if (el.scrollHeight > el.clientHeight) return false; } showMenu(-1); return true; })()`), true, "menus fit a small phone without vertical scrolling");
  await cmd("Emulation.setDeviceMetricsOverride", { width: 390, height: 844, deviceScaleFactor: 2, mobile: true });
  await cmd("Emulation.setDeviceMetricsOverride", { width: 1024, height: 768, deviceScaleFactor: 1, mobile: false });
  assert.notEqual(await evaluate(`getComputedStyle(document.querySelector("#theme")).display`), "none", "theme button stays visible on desktop");
  assert.equal(await evaluate(`getComputedStyle(document.documentElement).colorScheme`), "light", "desktop still honors the saved light theme");
  await cmd("Emulation.setDeviceMetricsOverride", { width: 390, height: 844, deviceScaleFactor: 2, mobile: true });
  await wait(() => evaluate(`navigator.serviceWorker.controller !== null`));
  await delay(350);
  await cmd("Network.enable");
  await cmd("Network.emulateNetworkConditions", { offline: true, latency: 0, downloadThroughput: 0, uploadThroughput: 0 });
  await cmd("Page.reload", { ignoreCache: true });
  await wait(() => evaluate(`document.querySelector("#scenePiece")?.textContent === "Moonlit" && document.documentElement.dataset.theme === "light" && document.querySelector("#colour")?.value === "1"`));
  assert.equal(await evaluate(`document.querySelector("#go").disabled`), false, "engine loads offline");
  await cmd("Network.emulateNetworkConditions", { offline: false, latency: 0, downloadThroughput: -1, uploadThroughput: -1 });
  await cmd("Page.navigate", { url: `http://grdn.test:${server.address().port}/` });
  await wait(() => evaluate(`document.querySelectorAll("#tracks button").length === 16 && document.querySelectorAll("#right details").length === 7`));
  assert.equal(await evaluate(`window.isSecureContext`), false, "LAN HTTP is insecure");
  assert.equal(await evaluate(`!!new AudioContext().audioWorklet`), false, "insecure contexts lack AudioWorklet");
  await evaluate(`document.querySelector("#go").click()`);
  await wait(() => evaluate(`document.querySelector("#msg").textContent.includes("AudioWorklet")`));
  assert.equal(await evaluate(`document.querySelector("#go").hidden`), false, "audio fallback stays disabled");
  assert.equal(await evaluate(`document.querySelector("#sceneStatus").textContent`), "Ready to grow");
  console.log("web UI: ok");
} finally {
  if (ws) ws.close();
  chrome.kill();
  server.close();
  await delay(200);
  fs.rmSync(profile, { recursive: true, force: true, maxRetries: 3, retryDelay: 100 });
}
