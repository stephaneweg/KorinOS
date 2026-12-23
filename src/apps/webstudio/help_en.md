# WebStudio

WebStudio makes websites on Korin, from the editor to the server. A site is a **folder**: nothing to convert, any
folder opens. What WebStudio remembers about a site is in its `.webstudio/` folder, which is never published.

## Getting started

* **New site**: choose a starter, its colours, a name. Empty, Simple page and Showcase site are always there; the
  **Site templates** package (webstudio-templates) adds twelve complete ones, with their fonts and photos. The site is
  created in `HOME:/sites/<name>`, with a git repository and a database if you tick them.
* **Open a folder** (Ctrl+O): a site you already have. A folder dropped on the window opens too.
* **From a server**: fetch a site by FTP, or clone a git repository.

## Seeing the site

* **F5** saves everything, starts the site's server and opens the page in **Jet**. After that, each **Ctrl+S** reloads
  the page. **Shift+F5** stops the server.
* The **Log**, at the bottom, shows each request. On a 404 line, *Create the file* makes the missing page.

## Writing

* **Completion** opens as you type, or with **Ctrl+Space**: tags and their attributes, CSS properties and their values,
  the site's classes and ids, files and images (with a preview and their size), colours. Enter or Tab takes the choice,
  Esc closes.
* **Ctrl+click** on a link opens the file; on a class, its rule in the style sheet.
* A **swatch** beside a line of CSS shows its colour; a click changes it.
* **Problems** are underlined: red, an error; yellow, a warning. The mouse says which one, a right click offers the
  fix. They are all in the *Problems* tab.
* **Ctrl+F** finds, **Ctrl+H** replaces, **Ctrl+Shift+F** finds and replaces in the whole site, **Ctrl+P** goes to a
  file, **Ctrl+G** to a line.
* **Alt+Up / Down** moves lines, **Shift+Alt+Down** copies them, **Ctrl+/** comments them, **Shift+Alt+F** redoes the
  indentation.
* In the pane, **F2** renames (and offers to fix the links to the file), **Del** deletes; files dropped there are
  copied.

## Databases

A database is an SQLite file of the site. Put it in the `.data/` folder: Korin's server does not serve it.

* A double click edits a cell; Enter saves it at once. A click on a column title sorts.
* **New query**: SQL, run by F5 (or only the selected text). *Copy for the page* puts the result in the clipboard as
  an HTML table. A saved query stays with the site.
* *Import a CSV* creates the table or fills an existing one: everything, or nothing.

## Reports

**New report** reads each page as a visitor does: broken links, unclosed HTML, accessibility, search engines, speed,
safety. Each remark says why it matters, how to fix it, and leads to the line. *Another address* makes the report of an
online site.

## Publishing

* **Remote › Settings**: the FTP address, the name and the password given by your hosting company, and the site's
  folder. The password goes into Korin's vault, never into the site's folder.
* **Publish** compares first, then shows what will be sent. Nothing is sent or deleted before the *Publish (n)*
  button. A file changed on both sides is left for you to decide.
* **Compare** also shows what has changed on the server; *Fetch* takes it. A file replaced here is kept in
  `.webstudio/kept/`.
* **Web server…** (This PC): serve this site from this PC, even when WebStudio is closed.

## Source code

With git: changed files are marked in the pane. **Commit** records the ticked files, **Push** and **Pull** exchange with
the server. For GitHub, the password asked for is an access token. When the same lines changed on both sides, nothing is
merged: settle it in a terminal.

## A starter of your own

A folder in `/apps/webstudio.app/templates/` with its `template.ini` (`name`, `description`, `order`, and one line
`palette = id | Name | #colour #colour…` per palette, whose file is `palettes/<id>.css`), and a 480 × 300
`preview.png`. `{{SITE}}` becomes the name of the site in the pages.

On the command line: `webstudio FOLDER`, or `webstudio --new NAME STARTER [PALETTE]`.
