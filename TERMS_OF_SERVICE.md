# Terms of Service

**Effective Date:** December 23, 2026  
**Project:** Waytzar — Native Wayland File Manager

These Terms of Service ("Terms") govern your access to and use of the Waytzar software, source code, release archives, documentation, and project web pages (collectively, the "Project") maintained by the Waytzar Maintainers ("we", "us", or "Maintainers").

By downloading, building, installing, or using Waytzar or visiting the Project's website and download pages, you agree to these Terms.

---

## 1. Open-Source License

Waytzar is free and open-source software licensed under the **Apache License, Version 2.0** (see [`LICENSE`](./LICENSE)).

- You may use, copy, modify, compile, and redistribute Waytzar in source or binary form in accordance with the Apache-2.0 License.
- Nothing in these Terms restricts any right granted to you under the Apache-2.0 License. In the event of any conflict regarding source or binary redistribution, the Apache-2.0 License controls.

## 2. Software Provided "As Is"

Waytzar performs direct filesystem operations on your computer, including moving, copying, renaming, modifying POSIX permissions, mounting and unmounting storage volumes via UDisks2, and permanently emptying XDG Trash directories.

- **No Warranty:** The Project is provided **"AS IS"** and **"AS AVAILABLE"** without warranties of any kind, whether express, implied, or statutory, including implied warranties of merchantability, fitness for a particular purpose, accuracy, or non-infringement.
- **User Responsibility & Backups:** You are solely responsible for verifying file operations, inspecting build scripts before running them with elevated privileges (`sudo`), and maintaining reliable backups of critical data.

## 3. Limitation of Liability

To the maximum extent permitted by applicable law, in no event shall the Waytzar Maintainers or Contributors be liable for any direct, indirect, incidental, special, consequential, or punitive damages—including data loss, filesystem corruption, interrupted workflows, or hardware issues—arising out of or relating to the use of or inability to use the Project.

## 4. Downloads, Packages, and Integrity Verification

- Official source archives (`waytzar-fedora.zip`) and Fedora RPM build instructions are published through the Project's Git repository and GitHub Pages site (`docs/downloads.html`).
- We publish SHA-256 checksums alongside official archives so you can verify package integrity before compiling or installing.
- Third-party mirrors, unofficial packages, or modified forks are not endorsed or verified by the Waytzar Maintainers.

## 5. Privacy & Zero Telemetry

Waytzar is designed to operate **100% locally** on your Linux desktop:

- **No Telemetry or Tracking:** The native Waytzar binary makes no outbound network requests, collects no analytics, and transmits no usage telemetry, crash dumps, or file metadata.
- **Local Configuration Only:** Preferences, custom `.toml` themes, bookmarks, and XDG Trash metadata are stored strictly in your local XDG directories (`~/.config/waytzar`, `~/.local/share/waytzar`, and `~/.local/share/Trash`).
- **Static Documentation Site:** The static GitHub Pages downloads site uses no tracking cookies, ad networks, or behavioral analytics. Standard web hosting access logs may be processed by GitHub Pages in accordance with GitHub's Privacy Statement.

## 6. Contributions

By submitting pull requests, patches, themes, documentation, or issue reports to the Waytzar repository, you represent that you have the right to contribute that material and agree that your contributions are licensed under the **Apache License, Version 2.0** (Section 5 of `LICENSE`).

## 7. Trademarks & Attribution

The name **Waytzar** and its visual assets identify this open-source project. You may refer to Waytzar accurately when describing the origin of the software or packaging unmodified builds, but you may not misrepresent modified forks as official Waytzar releases.

## 8. Changes to These Terms

We may update these Terms from time to time to reflect changes in distribution channels or legal requirements. Updated Terms take effect when committed to the official repository with a revised effective date.

---

*For full open-source licensing terms, please read [`LICENSE`](./LICENSE).*
