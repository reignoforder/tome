// SPDX-License-Identifier: GPL-3.0-or-later
// The theme menu's names for the two restyled themes (book/tome.css).
(function () {
    var names = { "mdbook-theme-coal": "Stone", "mdbook-theme-light": "Parchment" };
    for (var id in names) {
        var button = document.getElementById(id);
        if (button) button.textContent = names[id];
    }
})();

// A PDF button next to Print, when the site has the PDF (tome.pdf, which
// .github/workflows/book.yml builds with make book pdf; a local build hasn't).
(function () {
    var buttons = document.querySelector(".right-buttons");
    if (!buttons || location.protocol === "file:" || typeof path_to_root === "undefined") return;
    var url = path_to_root + "tome.pdf";
    fetch(url, { method: "HEAD" }).then(function (response) {
        if (!response.ok) return;
        var link = document.createElement("a");
        link.href = url;
        link.title = "The book as a PDF";
        link.setAttribute("aria-label", link.title);
        link.className = "tome-pdf-button";
        link.textContent = "PDF";
        buttons.insertBefore(link, buttons.firstChild);
    }).catch(function () {});
})();
