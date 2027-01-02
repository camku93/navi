# A Guide to Navi

This guide opens in zathura. Use vim keys (h/j/k/l) to move around, and / to search for text. + and - zoom in and out. Pages fit the window's width, a shows the whole page and s goes back. Super+Shift+f for fullscreen, and q to quit.

## Introduction - The philosophy of Navi

Navi is my build of dwm, which was inspired by Luke Smith's LARBS. Like LARBS, Navi functions as a keyboard-driven desktop, although there have been aesthetic overhauls to the vanilla dwm experience. If you have ever used LARBS or base dwm, then you will find Navi to be somewhat familiar.

Navi is built around the suckless tools dwm, st and slock, along with dwmblocks, rofi, dunst and picom. This guide will walk you through the way Navi functions as well as how to modify Navi to your own liking. You are encouraged to make it *your* own system!

### Basic principles of this system

- **Keyboard driven.** Everything in Navi is configured so your hands never have to leave the keyboard if you don't want them to.
- **Minimalism.** Every program that Navi comes with is lightweight and highly customizable, most of which are terminal-based programs. This works on the same keyboard-driven principles of this system. Navi is free of any and all soydevry!
- **Modularity.** Every part of Navi is its own small program, so if you don't like how something works, you can change it or swap it out without breaking the rest of your system.
- **Free software.** Navi only ships with software that respects the freedom of users. Meaning no proprietary junk or spyware is included.

This system also comes with two guides, the document you're reading right now and a simple keybinds guide. This one basically covers the whole system. The keybind guide is just a cheatsheet, every key Navi has on a few pages, for when you need to look one up quickly. Super+F1 opens this guide at any time, and Super+Shift+F1 opens the keybinds.

## Keyboard

The Super key (the Windows key) is central to Navi's bindings, while st's keys are on the Alt key so the two don't conflict. Navi's scripts are all in `~/.local/bin`. Like everything else in Navi, any of it can be changed, and the sections below will tell you where everything is located.

The shell uses zsh's normal editing keys, the same ones bash uses. If you'd rather edit commands with vi keys, the same way LARBS does, add `bindkey -v` to `~/.config/navi/zsh/.zshrc`.

## The status bar

On the left you will find your workspaces/tags, the center is the title of your focused window, and to the right is your network, volume, battery and time. Some of these icons are hidden unless they are being actively used, such as Bluetooth or music. If there are any system updates or updates from Navi's repo, you will see notification icons appear in this section of the status bar as well.

While your keyboard handles everything in Navi, every block can also be clicked, usually to open the program behind it or show more detail, and scrolling on volume, battery and music changes the volume, the brightness or the song. Right click any block to see further information on it. The question mark icon next to the power button opens this guide, and middle clicking it opens the keybinds. For customization, Shift+click any icon to open its script. On the left of the bar, right clicking a tag will show its windows next to yours, and scrolling on the tags will rapidly switch between them. Holding Super and clicking a tag sends your focused window there. Likewise, scrolling on the title will switch active windows.

Left clicking the layout symbol switches back to your previous layout, right clicking it switches to monocle, and scrolling on it cycles through the layouts.

Super+Alt+b switches the tags between numbers and icons. Numbers give you the traditional dwm experience, but if you'd rather have a dedicated icon for each kind of program, switch to icons and your programs will open on the tag that matches them, like your browser always opening in web. The icons are `tagicons`, which program goes where is `iconrules`, and windows that stay where they open are `iconskip`, all in `~/.local/src/dwm/config.h`. To add a program, run `xprop WM_CLASS` and click its window to get its name, then add it to `iconrules` and rebuild dwm.

Each block on the right is a script in `~/.local/bin` starting with `sb-`, so that's where you change what a block shows. Which blocks show up, their order and how often they update are set in `~/.local/src/dwmblocks/config.h`, and the clicks on the tags, layout and title are the `buttons[]` list in dwm's `config.h`.

### Adding a block

The bar is built off of Luke Smith's dwmblocks, so if you have ever added a block in LARBS, you already know how this works. Write a script in `~/.local/bin` that prints a line of text (copying one of Navi's `sb-` scripts is a good place to start), make it executable, and add a line for it in `~/.local/src/dwmblocks/config.h`:

```
{ "",	"sb-uptime",	60,		24 },
```

From left to right, that's the icon (left empty, since Navi's scripts draw their own), the script, how often it reruns in seconds, and a signal number nothing else is using. 2, 5 to 9, 13, 14 and 24 to 30 are all free. Then rebuild dwmblocks and restart it:

```
cd ~/.local/src/dwmblocks && sudo make install
pkill dwmblocks; setsid -f dwmblocks
```

If you want more blocks, like weather and memory, they are all in the `.local/bin/statusbar` folder of his voidrice repo. They're written for his setup, so some of them may need small changes to work in Navi.

## Key bindings

dwm arranges your windows into a stack, from your most important window to your least important, based on how you last manipulated them.

### Windows

- Super+j / Super+k – Focus the next or previous window
- Super+Tab – Focus the next window
- Super+z – Swap the focused window into the master spot
- Super+Shift+j / Super+Shift+k – Move the focused window down or up the stack
- Super+q – Close the focused window
- Super+Shift+space – Float or tile the focused window
- Super+Shift+f – Fullscreen
- Super+i / Super+o – More or fewer windows in the master area
- Super+h / Super+l – Shrink or grow the master area

If you want floating windows, Super+left drag with your mouse moves a window, disconnecting it from its grid. Super+right drag resizes it, and Super+middle click will make it float or snap it back into the tiles. Which programs float is the `rules` list in `~/.local/src/dwm/config.h`.

### Layouts and the bar

- Super+t – Tiled; press again to reset the master area's size and number of windows
- Super+Shift+t – Centered master
- Super+d – Dwindle (each new window takes half of the last one, so windows shrink gradually instead of becoming thin strips)
- Super+Shift+d – Spiral (the same halving, curling inward around the screen)
- Super+r – Floating
- Super+Shift+m – Monocle (one window at a time; the layout symbol shows how many are on the tag)
- Super+space – Back to the previous layout
- Super+b – Hide or show the bar
- Super+Shift+b – Move the bar between the top and bottom
- Super+Ctrl+b – Floating bar
- Super+Alt+b – Tags as numbers or icons

### Tags

- Super+1 to Super+9 – Go to that tag
- Super+Shift+1 to 9 – Send the focused window there
- Super+Ctrl+1 to 9 – Show that tag's windows alongside the current ones
- Super+Ctrl+Shift+1 to 9 – Put the focused window on that tag as well
- Super+Alt+1 to 9 – Hold to peek at that tag, let go to hide it
- Super+0 – Show every tag
- Super+Shift+0 – Put the focused window on every tag

Super+Alt+b switches the tags between numbers and icons (see [The status bar](#the-status-bar)). Hovering over a tag shows a small preview of its windows.

### Monitors

- Super+comma / Super+period – Focus the previous or next monitor
- Super+Shift+comma / Super+Shift+period – Send the focused window there
- Super+F4 – One screen, extended or mirrored
- Super+F6 – Make everything bigger or smaller

### Programs

- Super+Return – Terminal
- Super+Shift+Return – A floating terminal you can show and hide
- Super+p – Run menu
- Super+w – LibreWolf
- Super+f – lf, the file manager
- Super+c – Vim
- Super+Shift+c – Your personal wiki (vimwiki)
- Super+e – Mail (neomutt)
- Super+m – Music player (ncmpcpp)
- Super+v – Volume mixer (pulsemixer)
- Super+s – htop
- Super+Shift+s – Battery (battop)
- Super+n – Network (nmtui)
- Super+Shift+n – RSS reader (newsboat)
- Super+a – Calculator (qalc)
- Super+Shift+a – Calendar (calcurse)
- Super+Shift+p – Printer settings (CUPS, in your browser)

### System

- Super+F1 – This guide
- Super+Shift+F1 – The keybind guide
- Super+F2 – Menu of config files to edit
- Super+F3 – Search your files
- Super+Shift+F4 – Appearance
- Super+F5 / Super+Shift+F5 – Mount or unmount a USB drive, disc or phone
- Super+Shift+F6 – Night light on or off
- Super+F7 – Default programs
- Super+Shift+F7 – Theme
- Super+Ctrl+F7 – Dark or light mode for other programs
- Super+Alt+F7 – Programs to start at login
- Super+F8 – Bluetooth (bluetui)
- Super+Shift+F8 – Turn Bluetooth on or off
- Super+F12 – Torrents (tremc)
- Super+Shift+F12 – Turn the torrent service on or off
- Super+u – Update the system
- Super+Shift+u – Update Navi
- Super+Escape – Lock the screen
- Super+Backspace – Power menu
- Super+Shift+q – Log out
- Super+\` – Show the last notification again
- Super+Shift+\` – Close all notifications
- Super+Ctrl+\` – Do not disturb on or off

### Recording

- PrtSc – Screenshot
- Shift+PrtSc – Screenshot of an area you select
- Ctrl+PrtSc – Screenshot in 5 seconds, with a popup counting down
- Ctrl+Shift+PrtSc – Select an area, screenshot in 5 seconds
- Super+F9 – Record the screen, a monitor, a window, an area or the webcam, or stop recording
- Super+F10 – Pick your microphone, webcam and keyboard layout
- Super+F11 / Super+Shift+F11 – Webcam preview, floating in a corner or tiled

Your screenshots are saved to `~/Pictures/Screenshots`. Recordings with video, whether it's the screen, the webcam or both, are saved to `~/Recordings/Video`, and sound-only recordings to `~/Recordings/Audio`.

### In the terminal

- Ctrl+Shift+c or Alt+c – Copy
- Ctrl+Shift+v or Alt+v – Paste
- Shift+Insert – Paste
- Shift+click – Select from your last click to here
- Hold click and scroll – Keep selecting while scrolling
- Alt+Shift+l – Open the link under the selection
- Alt+y – Copy the link under the selection
- Alt+o – Copy the last command's output
- Alt+k / Alt+j or Alt+Up / Alt+Down – Scroll a line
- Alt+u / Alt+d or Shift+PageUp / Shift+PageDown – Scroll a page
- Alt+Shift+Up / Alt+Shift+Down – Bigger or smaller text (Alt+Shift+u and Alt+Shift+d for bigger steps)
- Alt+Shift+Home – Normal text size
- Alt+s / Alt+a – More or less see-through

### Other buttons

The media keys on your keyboard do what you'd expect. Volume up, down and mute change the volume by 5% and show a popup. The microphone mute key mutes your microphone, the brightness keys change the screen brightness by 10%, and play, next and previous control the music player.

## Changing the key bindings

Navi's keys are in `~/.local/src/dwm/config.h`, in the `keys[]` list. Each line is one binding: the modifier keys, the key, what it does, and what it runs. For example:

```
{ Mod4Mask, XK_w, spawn, SHCMD("librewolf") },
```

`Mod4Mask` is the Super key. The file also calls it `MODKEY`. `ShiftMask` is Shift, `ControlMask` is Ctrl and `Mod1Mask` is Alt. Join them with `|`, like `Mod4Mask|ShiftMask`. Key names start with `XK_`, and the full list is in `/usr/include/X11/keysymdef.h`. To run your own program or script, copy a line like the one above and change the key and the command.

Mouse bindings, for windows and for clicks on the bar, are in the `buttons[]` list in the same file.

After editing, rebuild dwm, then log out and back in:

```
cd ~/.local/src/dwm
sudo make install
```

The terminal's keys are in the `shortcuts[]` list in `~/.local/src/st/config.h`. There, `MODKEY` means Alt. Rebuild the same way in that folder, and new terminals get the change.

Navi's updates keep your edited `config.h` and put Navi's new version next to it as `config.h.navi-new`. The keybind guide (Super+Shift+F1) shows Navi's own keys, so it won't list the ones you change.

If you decide to change the keybinds Navi comes with and you want to keep track of your updated changes, that's what `KEYBINDS.md` is for. It's the same list as the keybind guide, just as a plain text file, so you can use Navi's keys as a base and write your own in. Copy it out of Navi's folder first so your edits won't get in the way if you update Navi:

```
cp ~/navi/docs/KEYBINDS.md ~/Documents/My-Keybinds.md
```

## The shell

Navi uses zsh, however your login shell isn't changed with this, so if you have other desktop environments they will keep whatever you had. If you'd rather use bash in Navi too, delete `~/.config/navi/use-zsh`, then log out and back in.

The settings, aliases and prompt are in `~/.config/navi/zsh/.zshrc`. The terminal's keys and scrollback are set in `~/.local/src/st/config.h`, and its font and transparency are in `~/.Xresources`.

## Vim

Vim is your default text editor. Super+c will open it as a blank file, while Super+Shift+c opens your personal wiki, which is made in vimwiki. Navi installs gvim, which comes with clipboard support, so your y and p keys work with the system's clipboard. Vimwiki, as mentioned, is also included. It's a folder of linked notes located in `~/vimwiki`. `:help vimwiki` will cover questions you have on how this works, but basically vimwiki acts as a notebook inside Vim. Every page is a plain markdown file, so you can read or edit it with anything. Press Enter on a word to turn it into a link, press Enter again to open that page, and Backspace takes you back. Super+Shift+c always opens on the index page, `~/vimwiki/index.md`.

Settings for Vim are in `~/.config/vim/vimrc`, and GVim's look is in `~/.config/vim/gvimrc`.

## Email

Navi comes with Luke Smith's mutt-wizard, which sets up neomutt for you. mutt-wizard keeps your email password in `pass`, so before adding an account you'll need a GPG key and `pass` set up:

```
gpg --full-generate-key
pass init you@example.com
```

Then add your account:

```
mw -a you@example.com
```

Super+e opens your mail. Navi checks for new mail every 2 minutes, and the mail icon on the bar shows how many unread messages you have. Click it to open your mail, or middle click to check right away. Your GPG passphrase is remembered until you log out, so you only type it once. Gmail and some other providers need an app password instead of your normal one. `man mw` covers the rest.

## Files and music: lfv and ncmpcppv

Two programs you get with Navi are also their own projects:

- **lfv** is the previewer for lf. Moving onto a file shows a preview of what that file is.
- **ncmpcppv** wraps ncmpcpp, the music player on Super+m, and adds the playing song's album art and an audio visualizer.

### lf

- h / j / k / l or the arrows – Up a folder, down, up, open
- gg / G – Top or bottom of the list
- gh – Your home folder
- Space – Select a file and move down
- v / u – Select everything else, or unselect all
- y / d / p – Copy, cut or paste the selected files
- c – Forget what was copied or cut
- r – Rename
- b – Set the selected image as the wallpaper
- / – Search, then n / N for the next or previous match
- f – Jump to the next file starting with a letter
- zh – Show or hide hidden files
- e – Open the file in Vim
- w – Open a shell in the current folder (type `exit` to go back)
- `:delete` – Delete the selected files, after asking
- F1 – lf's manual
- q – Quit

To change the wallpaper, select an image in lf and press b, or run `setbg image.jpg`. Navi's own wallpaper is in `~/Pictures/Wallpapers`. For setting a folder to present your images as a slideshow, see [Appearance](#appearance).

Navi's lf keys and settings are in `~/.config/lf/lfrc`.

### ncmpcpp

- 1 – The playlist
- 2 – Your music folder
- 4 – The library, by artist and album
- Up / Down – Move
- Enter – Play the song, or open the folder
- Space – Add to the playlist
- p / s – Pause, or stop
- \> / < – Next or previous song
- f / b – Skip forward or back in the song
- \+ / - – Volume
- r / z – Repeat, or random
- Delete / c – Remove from the playlist, or clear it
- / – Search the list
- u – Look for new music after adding some
- l / i – Lyrics, or song info
- F1 – Every key
- q – Quit

All music plays from your `~/Music` folder. If you'd prefer a different folder, change `music_directory` in `~/.config/mpd/mpd.conf`.

## Themes

You can change Navi's color scheme with Super+Shift+F7, which will affect the bar, popups, menus, terminal and TUIs.

You can also modify or make your own theme. Just copy one from `~/.local/share/navi/themes` into `~/.config/navi/themes` under a new name, then change its colors. `man navi-theme` explains the file.

## Appearance

Super+Shift+F4 opens the Appearance menu, where you can change how Navi looks without having to edit any config files.

- **Bar:** how your tags look, which modules show up and where they go, the clock, the height and the background.
- **Windows:** gaps, terminal padding, rounded corners, borders and glow.
- **Animations:** how windows open, close and move, and what happens when you switch tags. Menus and notifications can have their own, and a tag or window can bounce when a program wants your attention.
- **Fonts:** the fonts and text sizes for the bar, menus, terminal and programs.
- **Cursor:** its style, color and size. It can also follow your theme's color.
- **Wallpaper:** turns a folder of pictures into a slideshow that fades from one to the next. You can pick the folder, how often it changes and how long the fade takes.
- **Reset:** puts everything back to Navi's defaults.

Where a menu asks for a number, you can pick one from the list or type your own.

Your choices are saved in `~/.config/navi/appearance`. The menu itself is a script, `~/.local/bin/navi-appearance`, so if you want to add your own options or change the ones it has, that's where you do it.

## Fonts

The bar's font is `fonts` in `~/.local/src/dwm/config.h`, and the bar blocks use it too. The terminal's is the `st.font` line in `~/.Xresources`. Menus are in `~/.config/rofi`, popups in `~/.config/dunst/dunstrc`, and the lock screen in `~/.local/src/slock/config.h`. Use a Nerd Font. To find a font's exact name, run `fc-list : family`. Or if you prefer, an easier way to set your fonts is through the Appearance menu (Super+Shift+F4).

## Dark and light modes

Since most people prefer dark mode (myself included), it's easy to switch most programs between dark and light mode with Super+Ctrl+F7. It's dark by default and works with GTK and Qt 6 programs, but not with programs that have their own theme setting. If you have other desktop environments installed, this change will only affect Navi, so other desktops keep their own look.

To use other GTK themes, change the names in `~/.local/bin/program-mode`, then press Super+Ctrl+F7 twice. Your choice is saved in `~/.config/navi/program-mode`.

## Programs at login

Super+Alt+F7 lists your programs. Pick one to put a * next to it, and it starts every time you log in. Pick it again to take it off. The list is in `~/.config/navi/startup`.

## Everything else

- **Notifications:** Super+\` brings back the last popup, Super+Shift+\` clears them all, and Super+Ctrl+\` holds new ones until you turn it off. Settings are in `~/.config/dunst/dunstrc`.
- **Power:** reboot and power off don't ask for your password. The screen locks after 15 minutes, before the computer sleeps, and when you close a laptop's lid, but not while a video is playing. The 15 minutes is the `xset s 900 0` line in `~/.xinitrc`, and the lock screen's look is in `~/.local/src/slock/config.h`.
- **Battery:** you're warned at 15% and 5%, and at 3% the laptop sleeps a minute later unless you plug in.
- **Night light** (Super+Shift+F6) warms the screen in the evening and puts it back in the morning, on a schedule in `~/.config/gammastep/config.ini`.
- **Phones:** show up in the mount menu (Super+F5) next to USB drives. Unlock the phone and pick File transfer in its USB notification, and it mounts at `~/Phone`.
- **Printing:** Super+Shift+p opens the printer settings (CUPS) in your browser. From a terminal, `lp file.pdf` prints a file.
- **In the background,** Navi checks for updates every hour, warns you when a drive is 90% full, and remembers your GPG passphrase until you log out.

## Updating

Super+u updates the whole system, and Super+Shift+u updates Navi. Navi's update shows what changed first (press d to see it in full), and keeps any file you've edited, saving its own version next to yours with `.navi-new` on the end. If an update goes wrong, `navi-update --undo` puts the last one back. If you'd rather not be reminded about Navi updates, press s at that question. Super+Shift+u still updates whenever you want, and `navi-update --checks on` turns the reminders back on.

## Configuration

- Navi's scripts are in `~/.local/bin`.
- Program configs are in `~/.config`, and Navi's own settings are in `~/.config/navi`.
- dwm, st, dwmblocks and slock are configured in `config.h` in their folders under `~/.local/src`. After editing one, run `sudo make install` in that folder. dwm changes show after you log out and back in, st changes show in new terminals, and for dwmblocks run `pkill dwmblocks; setsid -f dwmblocks`.
- Super+F2 opens a menu of most of these files.
- Scripts and configs open in Vim. To use another editor, change `EDITOR` in `~/.xinitrc` and `~/.config/navi/zsh/.zshrc`.

## Uninstalling

`navi-uninstall` puts back the configs you had before Navi and moves Navi's own files to `~/.navi-uninstalled-DATE`, so nothing is lost. It also removes dwm, st, dwmblocks and slock, the Navi login session and the tty1 startup lines. Your packages, `~/navi`, your backups and folders like `~/Documents` stay. Log out right after.
