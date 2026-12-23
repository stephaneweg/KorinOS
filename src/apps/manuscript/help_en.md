# Manuscrit

The novel workshop: the outline on the left, the text in the middle, the scene or the copilot on the right.

## Start

- **New novel** gives a blank page; **Import** takes a `.md` or `.txt` file, or a folder with one file per chapter.
- Before importing, each kind of line (`#`, `##`, `###`, `***`...) gets a role, which you can change on the right. Your files are only read.
- A novel is a folder in `HOME:/documents/manuscript`: one Markdown file per scene, the outline in `novel.md`. It saves itself.

## Write

- `*italic*` and `**bold**` (Ctrl+I, Ctrl+B); the marks only show in the paragraph you are in. `-- ` at the start of a line gives the dialogue dash.
- Ctrl+Enter: new scene. Alt+Up, Alt+Down: previous, next scene. F9: text only. Ctrl+F: search the whole novel.
- Right-click a scene, a chapter or a part in the outline to rename, move or add.
- The strip at the bottom is the novel seen from its edge: one block per scene, solid when reviewed, empty when still to write.

## The copilot

- Select a passage, then **Reference to the copilot** (Ctrl+L); several passages, scenes or chapters can go with one message.
- Ask for a correction, a rewrite, an opinion. It changes the text only when you ask; otherwise it answers, or leaves remarks.
- Ctrl+Z undoes at once everything a message changed.
- It uses Claude Code (the `claude-code` package) and your account: sign in once by typing `claude` in a terminal. What it reads of the novel is sent to Claude.

## The outline as cards

- **Cards** (F5) shows the whole novel: one row per chapter, one card per scene, with its summary or its first words.
- Pick up a card and put it elsewhere: a line shows where it will go. Pick up a chapter by its number or title. Esc gives up, Ctrl+Z puts things back.
- Double-click or Enter: open the text. Arrows: go from card to card. Alt+Left, Alt+Right: move the card. Del: delete the scene.
- The lists at the top show only the scenes to write, or those of one character.
