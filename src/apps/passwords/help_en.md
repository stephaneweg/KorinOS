# Passwords

Your user names and passwords, encrypted, in one app. To open it: your session password.

## Entries

- **New entry** (Ctrl+N): a title, a user name, a password, a site, a category and notes.
- A double-click (or Ctrl+E) edits an entry. The old password stays in **Old passwords** (the last ten).
- **Find** (Ctrl+F) looks everywhere: titles, user names, sites, categories and notes, ignoring accents.
- **To review** shows weak passwords, and those used in several entries.
- An entry moved to the **trash** stays there 30 days, then is deleted forever.

## Show and copy

- The eye shows the password for 30 seconds.
- **Copy** (Ctrl+P): paste with Ctrl+V. The password never enters the clipboard history and is erased after 30 seconds. Another copy replaces it.
- Ctrl+B copies the user name; Ctrl+U opens the site in Jet.

## Fill a field directly

In any program, click the field to fill, then press **Ctrl+Alt+P**. A small window shows your entries; those whose name or site is in the window's title come first. Type a few letters to search, then:

- **Enter** types the password;
- **Shift+Enter** types the user name;
- **Ctrl+Enter** types the user name, goes to the next field (Tab) and types the password: click the user name field first.

Nothing goes through the clipboard, and the form is never sent for you: you confirm it yourself. Check the program's name at the top of the small window before filling. After a first fill, the session password is not asked again until the app locks.

## Generator

**Generator** (Ctrl+G), or **Generate…** in an entry: random characters, or a **phrase of words**, easier to remember and type.

## Locking

The app locks after 5 minutes without activity (File, Preferences), and with Ctrl+L. An entry left open with changes is saved.

## Rescue password and backups

- Changing the session password changes nothing for your entries. But if it is **reset without the old one**, Korin's vault is emptied, and the key of your entries with it.
- The **rescue password** (File menu) then opens your entries again. Write it on paper: nobody can recover it.
- **Back up** (Ctrl+S) writes a `.kpw` file encrypted with a password of its own. Keep it elsewhere, on a USB stick for example. **Restore** (Ctrl+O) adds its entries to yours; the most recent one wins.
