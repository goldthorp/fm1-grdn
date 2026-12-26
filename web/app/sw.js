/* SPDX-License-Identifier: MPL-2.0 */
const CACHE = "grdn-1-web-v71";
const FILES = ["./", "index.html", "worklet.js", "amb.wasm", "manifest.webmanifest", "icon.svg", "icon.png"];
self.addEventListener("install", (event) => {
  event.waitUntil(caches.open(CACHE).then((cache) => cache.addAll(FILES)));
});
self.addEventListener("activate", (event) => {
  event.waitUntil(caches.keys().then((keys) => Promise.all(keys.filter((key) => key !== CACHE && key.startsWith("grdn-1-web-")).map((key) => caches.delete(key)))).then(() => self.clients.claim()));
});
self.addEventListener("fetch", (event) => {
  const request = event.request, url = new URL(request.url);
  if (request.method !== "GET" || url.origin !== self.location.origin || !FILES.some((file) => new URL(file, self.location).pathname === url.pathname)) return;
  event.respondWith(fetch(request).then(async (response) => {
    if (response.ok) {
      const copy = response.clone();
      await caches.open(CACHE).then((cache) => cache.put(request, copy));
      return response;
    }
    return caches.match(request).then((cached) => cached || response);
  }).catch(() => caches.match(request).then((cached) => {
    if (cached) return cached;
    return Response.error();
  })));
});
