"use strict";
const target = location.hash.slice(1);
if (location.protocol === "file:") {
    // Chromium uses the initial path as the Wayland app ID. Keep it constant
    // so the shell can match the window to its desktop entry.
    const login = new URL(target);
    if (login.protocol === "file:" && !login.host && login.pathname.endsWith("/login.html"))
        location.replace(login.href);
} else if (location.hostname === "127.0.0.1" && /^[A-Za-z0-9_-]+$/.test(target)) {
    // Redeem the link from mDeveloper's origin. A redirect straight from a file
    // would withhold the Strict session cookie and bring up the pairing page.
    location.replace("/?t=" + target);
}
