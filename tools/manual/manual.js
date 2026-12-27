"use strict";
const query = document.querySelector("#query");
const results = document.querySelector("#results");
const menu = document.querySelector("#menu");
const nav = document.querySelector("#chapters");

function search() {
    const term = query.value.trim().toLowerCase();
    results.replaceChildren();
    results.hidden = !term;
    if (!term) return;
    const words = term.split(/\s+/);
    const hits = [];
    for (const [title, heading, path, body] of meshIndex) {
        const name = title.toLowerCase();
        const section = heading.toLowerCase();
        const key = name + " " + section;
        if (!words.every(word => key.includes(word) || body.includes(word))) continue;
        let score = 0;
        if (path.toLowerCase() === "specialists/" + term + ".html") score = 6;
        else if (term.includes("@") && path === "reference/formats/imports.html" &&
                 body.split(/\s+/).includes(term)) score = 5;
        else if (section === term || name === term) score = 4;
        else if (section.startsWith(term) || name.startsWith(term)) score = 3;
        else if (key.includes(term)) score = 2;
        else if (body.includes(term)) score = 1;
        hits.push({title, heading, path, score});
    }
    hits.sort((a, b) => b.score - a.score || a.path.length - b.path.length);
    const listed = new Set();
    for (const item of hits) {
        const page = item.path.split("#")[0];
        if (listed.has(page)) continue;
        listed.add(page);
        const link = document.createElement("a");
        link.href = document.body.dataset.root + item.path;
        link.textContent = item.title + (item.title === item.heading ? "" : " / " + item.heading);
        results.append(link);
        if (listed.size === 14) break;
    }
    if (!listed.size) results.textContent = "No matching pages. Try an operation name or specialist ID.";
}
query.addEventListener("input", search);
query.addEventListener("focus", search);
document.addEventListener("keydown", e => {
    if (e.key === "/" && e.target !== query && !e.ctrlKey && !e.metaKey) {
        e.preventDefault();
        query.focus();
    } else if (e.key === "Escape") {
        results.hidden = true;
        query.blur();
        menu.setAttribute("aria-expanded", "false");
        nav.classList.remove("open");
    } else if (e.target === query && e.key === "Enter") {
        results.querySelector("a")?.click();
    } else if (e.target === query && e.key === "ArrowDown") {
        e.preventDefault();
        results.querySelector("a")?.focus();
    }
});
document.addEventListener("click", e => {
    if (e.target !== query) results.hidden = true;
});
menu.addEventListener("click", () => {
    menu.setAttribute("aria-expanded", String(nav.classList.toggle("open")));
});
const current = nav.querySelector("[aria-current]");
if (current && current.offsetTop > nav.clientHeight) nav.scrollTop = current.offsetTop - nav.clientHeight / 2;
