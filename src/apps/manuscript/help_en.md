# Manuscrit

The novel workshop: the outline on the left, the text in the middle, the scene or the copilot on the right.

## Start

- **New novel** gives a blank page; **Import** takes a `.md` or `.txt` file, a folder with its subfolders, or a git repository.
- Before importing, each kind of line (`#`, `##`, `###`, `***`...) gets a role, which you can change on the right. Your files are only read.
- A novel is a folder in `HOME:/documents/manuscript`: one Markdown file per scene, the outline in `novel.md`. It saves itself.

## Write

- The bar above the text formats it: kind of paragraph (text, subheading, quote, list), bold (Ctrl+B), italic (Ctrl+I), strikethrough, bullets, numbers, indent. The **Format** menu has the same commands.
- Without a selection, bold, italic and strikethrough apply to the word at the caret, or to what you type next.
- In a list: Enter adds a line, Enter twice leaves it, Tab and Shift+Tab change the indent.
- While typing: `-- ` gives the dialogue dash, `- ` a bullet, `1. ` a number, `> ` a quote; Ctrl+Z if you did not mean it.
- The files stay in Markdown, but its signs never show on the page.
- Ctrl+Enter: new scene. Alt+Up, Alt+Down: previous, next scene. F9: text only. Ctrl+F: search the whole novel.
- Right-click a scene, a chapter or a part in the outline to rename, move or add.
- The strip at the bottom is the novel seen from its edge: one block per scene, solid when reviewed, empty when still to write.

## Volumes

- A novel can have several volumes: **Novel, New volume**, or right-click a chapter, then **Start a volume here**. Chapters are numbered within each volume.
- The outline opens the volume you are writing in; click another one to go there. Right-click a volume to rename it, move it or join it to the previous one.
- When you import a folder, each subfolder becomes a volume, a part or a chapter, as you choose. Those of characters and places give sheets; notes and README are left out. Change this at the end of each file's line.

## Reading

- **Read** (F4, or at the top of the window) shows the novel in pages, like a book: two side by side if the window is wide.
- The arrows, Space, the wheel or a click on a side turn the page; Home and End go to the ends of the chapter.
- **Contents** (F6) shows the chapters; Ctrl++ and Ctrl+- change the text size; F9 removes everything else.
- Esc or Enter goes back to writing, at the page you were reading.

## The git repository

- **File, Import from a git repository** copies the repository and reads your chapters. Your files only change when you publish.
- **Publish to git** (Ctrl+G) rewrites the changed passages, and only those, in your original files, then sends them. The window first shows which files will change.
- What others changed in the repository is taken first. If the same passage changed on both sides, your version stays and the other becomes a remark of the scene. **Get** takes without sending.
- A new chapter gets its own file. The order of chapters comes from the file names: moving them in the outline renames nothing in the repository.
- Summaries, remarks and sheets go in the `manuscript` folder of the repository if you tick the box.
- For a novel without a repository, create an empty one on your server and paste its address.
- If the same passage changed on both sides, nothing is merged or lost, and the files concerned are named.
- It needs the `git` package and an `https://` address. The password is the access token created on the repository's site.

## The copilot

- Select a passage, then **Reference to the copilot** (Ctrl+L); several passages, scenes or chapters can go with one message.
- Ask for a correction, a rewrite, an opinion. It changes the text only when you ask; otherwise it answers, or leaves remarks.
- Ctrl+Z undoes at once everything a message changed.
- It uses Claude Code (the `claude-code` package) and your account: sign in once by typing `claude` in a terminal. What it reads of the novel is sent to Claude.

## The interview

- **Copilot > Interview**: the copilot asks you about the plot, the world, a scene, a character or a subject of yours. It first reads what is already written.
- One question at a time: click an answer, or write your own. **Skip this question** changes the angle.
- **Finish** asks for a summary: what is decided, what is still open, and where to file it. Nothing is written in the novel before you agree, and the text of the scenes is never touched.
- The interview is kept in the novel's `interviews` folder: you can close the app and resume it later.

## The outline as cards

- **Cards** (F5) shows the whole novel: one row per chapter, one card per scene, with its summary or its first words.
- Pick up a card and put it elsewhere: a line shows where it will go. Pick up a chapter by its number or title. Esc gives up, Ctrl+Z puts things back.
- Double-click or Enter: open the text. Arrows: go from card to card. Alt+Left, Alt+Right: move the card. Del: delete the scene.
- The lists at the top show only the scenes to write, or those of one character.
