#!/bin/bash

set -u

NAVI_DIR=$(cd "$(dirname "$0")" && pwd)
VERSION=$(git -C "$NAVI_DIR" describe --tags --abbrev=0 --match 'v[0-9]*' 2>/dev/null)
. "$NAVI_DIR/lib/navi-files.sh"
STAMP=$(date +%Y%m%d-%H%M%S)
BACKUP="$HOME/.navi-backup-$STAMP"
MISSING=()
AUTOSTART=0
INIT=unknown

LOG="$HOME/.local/state/navi/install.log"
WARNINGS=()
NETSWITCH=
BUILD_FAILED=()
UI=0
[ -t 0 ] && [ -t 1 ] && [ "${TERM:-dumb}" != dumb ] && UI=1

say() {
	if [ $UI -eq 1 ]; then
		printf '@@ %s\n' "$*"
	else
		printf '\n\033[1;35m==> %s\033[0m\n' "$*"
	fi
}
warn() { WARNINGS+=("$*"); printf '!! %s\n' "$*" >&2; }
die()  { ui_end; printf '\033[1;31mxx %s\033[0m\n' "$*" >&2; exit 1; }
progress() { [ $UI -eq 1 ] && printf '@@%% %s %s\n' "$1" "$2"; return 0; }

STEPS=5
OX=0 OY=0 ROWS=24 COLS=80 SMALL=0 WINCHED=0 STTY='' KEY=''
dashes() { local s; printf -v s '%*s' "$1" ''; printf '%s' "${s// /─}"; }
RULE=$(dashes 66) BOXTOP="┌─ output $(dashes 54)┐" BOXBOT="└$(dashes 63)┘"
BANNER=(
	'▀█▄          |                          ▀'
	'  ▀█▄        |  █▀▀▀▄   ▀▀▀▀▄  █   █  ▀▀█'
	'    ██       |  █   █   ▄▄▄▄█  ▐▌ ▐▌    █'
	'  ▄█▀        |  █   █  █    █   █ █     █'
	'▄█▀    ▄▄▄▄▄ |  █   █  ▀▄▄▄▄█   ▐█▌   ▄▄█▄▄'
)

PALETTE=(0d0d12 cc3333 8b9ab8 d9b3c0 5c6b8a b8567f 3a2230 e8eaf0
	0d0d12 cc3333 8b9ab8 d9b3c0 5c6b8a b8567f 3a2230 ffffff)

rgb() { printf '%d;%d;%d' "0x${1:0:2}" "0x${1:2:2}" "0x${1:4:2}"; }

set_colors() {
	if [ "${TERM:-}" = linux ]; then
		ACC=$'\033[1;35m' TXT=$'\033[22;37m' BRT=$'\033[1;37m' DIM=$'\033[22;32m'
		FNT=$'\033[22;34m' BAD=$'\033[1;31m' SEL=$'\033[45;1;37m' EMP=$'\033[22;36m'
		OFF=$'\033[0m'
	else
		local bg
		bg="48;2;$(rgb 0d0d12)"
		OFF=$'\033'"[0;38;2;$(rgb e8eaf0);${bg}m"
		ACC=$'\033'"[1;38;2;$(rgb b8567f)m" TXT=$'\033'"[22;38;2;$(rgb e8eaf0)m"
		BRT=$'\033'"[1;38;2;$(rgb ffffff)m" DIM=$'\033'"[22;38;2;$(rgb 8b9ab8)m"
		FNT=$'\033'"[22;38;2;$(rgb 5c6b8a)m" BAD=$'\033'"[1;38;2;$(rgb cc3333)m"
		EMP=$'\033'"[22;38;2;$(rgb 3a2230)m"
		SEL=$'\033'"[1;38;2;$(rgb ffffff);48;2;$(rgb b8567f)m"
		ACC+=$'\033'"[${bg}m" TXT+=$'\033'"[${bg}m" BRT+=$'\033'"[${bg}m"
		DIM+=$'\033'"[${bg}m" FNT+=$'\033'"[${bg}m" BAD+=$'\033'"[${bg}m" EMP+=$'\033'"[${bg}m"
	fi
}
set_colors

ui_start() {
	[ $UI -eq 1 ] || return 0
	local i
	if [ "$TERM" = linux ]; then
		for i in "${!PALETTE[@]}"; do
			printf '\033]P%x%s' "$i" "${PALETTE[i]}"
		done
	fi
	STTY=$(stty -g 2>/dev/null)
	stty -echo 2>/dev/null
	printf '\033[?1049h\033[?25l'
	trap cleanup EXIT
	trap 'exit 130' INT TERM
	trap 'WINCHED=1' WINCH
}

ui_end() {
	[ $UI -eq 1 ] || return 0
	[ "$TERM" = linux ] && printf '\033]R'
	printf '\033[0m\033[?25h\033[?1049l\033[0m\033[2J\033[H'
	[ -n "$STTY" ] && stty "$STTY" 2>/dev/null
	UI=0
}

term_size() {
	local s
	s=$(stty size </dev/tty 2>/dev/null) || s='24 80'
	ROWS=${s% *} COLS=${s#* }
}

resized() {
	local r=$ROWS c=$COLS w=$WINCHED
	WINCHED=0
	term_size
	[ "$w" = 1 ] || [ "$r" != "$ROWS" ] || [ "$c" != "$COLS" ]
}

at() { printf '\033[%d;%dH' $(( $1 + OY )) $(( $2 + OX )); }

put() { at "$1" 5; printf '%s%s%s' "$2" "$3" "$OFF"; }

center() {
	local c=$(( (COLS - ${#3}) / 2 + 1 ))
	[ $c -lt 1 ] && c=1
	printf '\033[%d;%dH%s%.*s%s' "$1" "$c" "$2" "$COLS" "$3" "$OFF"
}

fit() {
	local need=$(( $1 > 24 ? $1 : 24 ))
	term_size
	printf '%s\033[H\033[2J' "$OFF"
	if [ "$COLS" -lt 72 ] || [ "$ROWS" -lt "$need" ]; then
		SMALL=1 OX=0 OY=0
		local r=$(( ROWS / 2 - 1 ))
		[ $r -lt 1 ] && r=1
		center $r "$BRT" "Make this window bigger"
		center $(( r + 1 )) "$DIM" "The installer needs 72x$need (this is ${COLS}x$ROWS)"
		[ -n "${2:-}" ] && center $(( r + 3 )) "$FNT" "$2"
		return 1
	fi
	SMALL=0
	OX=$(( (COLS - 72) / 2 ))
	OY=$(( (ROWS - $1) / 2 ))
	return 0
}

head() {
	local r=1 a b
	for a in "${BANNER[@]}"; do
		b=${a#*|}
		at $r 5; printf '%s%s%s%s%s' "$ACC" "${a%%|*}" "$BRT" "$b" "$OFF"
		r=$(( r + 1 ))
	done
	put 7 "$DIM" "Nimble Arch Visual Interface${VERSION:+ · $VERSION}"
	put 9 "$FNT" "$RULE"
}

wait_key() {
	local redraw=$1 rc
	while :; do
		IFS= read -rsn1 -t 0.5 KEY && { [ "$SMALL" = 0 ] && return 0; continue; }
		rc=$?
		[ $rc -gt 128 ] || return 1
		resized && $redraw
	done
}

package_count() { grep -cvE '^[[:space:]]*(#|$)' "$NAVI_DIR/packages.txt"; }

distro_id() { [ -r /etc/os-release ] && (. /etc/os-release; echo "${ID:-}"); }

aur_line() {
	[ "$(distro_id)" = parabola ] && return 0
	if command -v yay >/dev/null 2>&1; then
		echo "Installs a few programs from the AUR with yay"
	else
		echo "Installs yay, then a few programs from the AUR"
	fi
}

CHOICE=0
draw_buttons() {
	if [ $CHOICE -eq 0 ]; then
		put 23 "$SEL" " Install "
	else
		put 23 "$TXT" " Install "
	fi
	at 23 17
	if [ $CHOICE -eq 1 ]; then printf '%s Quit %s' "$SEL" "$OFF"; else printf '%s Quit %s' "$TXT" "$OFF"; fi
	at 23 33; printf '%sLeft/Right to choose, Enter to confirm%s' "$FNT" "$OFF"
}

draw_welcome() {
	local r=14 line
	fit 23 || return 0
	head
	put 11 "$BRT" "This installs Navi for $ACC$USER$BRT on this computer."
	put 13 "$DIM" "What happens"
	for line in "Installs $(package_count) packages from your repos" "$AUR" \
		"Builds dwm, st, dwmblocks, slock and rofi from source" \
		"Copies Navi's configs; any files it replaces are backed up"; do
		[ -n "$line" ] || continue
		put $r "$ACC" "•$TXT $line"
		r=$(( r + 1 ))
	done
	put 19 "$DIM" "Takes about 10-20 minutes."
	put 21 "$FNT" "$RULE"
	draw_buttons
}

welcome() {
	local key seq
	AUR=$(aur_line)
	if [ $UI -ne 1 ]; then
		printf 'This installs Navi%s for %s.\n' "${VERSION:+ $VERSION}" "$USER"
		printf 'Proceed with installation? [Y/n] '
		read -r key || key=
		case $key in [Nn]*) printf 'Installation cancelled.\n'; exit 0 ;; esac
		return 0
	fi
	draw_welcome
	while :; do
		wait_key draw_welcome || { CHOICE=1; break; }
		case $KEY in
		$'\033')
			read -rsn2 -t 0.1 seq
			case $seq in '[C') CHOICE=1 ;; '[D') CHOICE=0 ;; esac ;;
		l|$'\t') CHOICE=$(( 1 - CHOICE )) ;;
		h) CHOICE=0 ;;
		q) CHOICE=1; break ;;
		'') break ;;
		esac
		draw_buttons
	done
	if [ $CHOICE -eq 1 ]; then
		ui_end
		printf 'Installation cancelled.\n'
		exit 0
	fi
}

PMSG=
draw_password() {
	fit 13 || return 0
	head
	put 11 "$BRT" "Your password is needed to install packages."
	put 13 "$TXT" "$PMSG"
}

read_password() {
	local seq
	PW=
	draw_password
	while wait_key draw_password; do
		case $KEY in
		'') return 0 ;;
		$'\177'|$'\b') PW=${PW%?} ;;
		$'\033') read -rsn2 -t 0.1 seq ;;
		*) PW+=$KEY ;;
		esac
	done
	return 1
}

get_password() {
	local ok=0
	if sudo -n true </dev/null 2>/dev/null; then
		:
	elif [ $UI -ne 1 ]; then
		sudo -v || die "sudo failed."
	else
		PMSG="[sudo] password for $USER: "
		for _ in 1 2 3; do
			read_password || break
			if printf '%s\n' "$PW" | sudo -S -p '' -v >/dev/null 2>&1; then
				ok=1
				break
			fi
			PMSG="Sorry, try again. [sudo] password for $USER: "
		done
		PW=
		[ $ok -eq 1 ] || die "Wrong password."
	fi
	allow_sudo
}

SUDO_TEMP=/etc/sudoers.d/zz-navi-install-temp
SUDO_ALLOWED=0
KLEVEL=

allow_sudo() {
	local tmp
	tmp=$(mktemp) || return 0
	printf '%s ALL=(ALL) NOPASSWD: ALL\n' "$USER" > "$tmp"
	if sudo visudo -cf "$tmp" </dev/null >/dev/null 2>&1 && sudo install -m440 "$tmp" "$SUDO_TEMP" </dev/null; then
		SUDO_ALLOWED=1
	fi
	rm -f "$tmp"
	if [ $UI -eq 1 ] && [ "$TERM" = linux ]; then
		KLEVEL=$(cut -f1 /proc/sys/kernel/printk 2>/dev/null)
		sudo dmesg -n 1 </dev/null >/dev/null 2>&1 || KLEVEL=
	fi
}

cleanup() {
	[ -n "$KLEVEL" ] && sudo -n dmesg -n "$KLEVEL" </dev/null >/dev/null 2>&1
	[ "${SUDO_ALLOWED:-0}" = 1 ] && sudo -n rm -f "$SUDO_TEMP" </dev/null
	ui_end
}

draw_step() {
	local i
	fit 24 "The install keeps going in the meantime." || return 0
	head
	put 11 "$BRT" "$title"
	at 11 60; printf '%sstep %d of %d%s' "$DIM" "$n" "$STEPS" "$OFF"
	put 16 "$FNT" "$BOXTOP"
	for (( i = 17; i <= 21; i++ )); do
		at $i 5; printf '%s│%63s│%s' "$FNT" '' "$OFF"
	done
	put 22 "$FNT" "$BOXBOT"
	put 24 "$FNT" "Full log: ${LOG/#$HOME/\~}"
	frame
}

frame() {
	local pct w=52 fill bar rest out l i
	[ "$SMALL" = 0 ] || return 0
	pct=$(( ( (n - 1) * 1000 + frac ) / STEPS / 10 ))
	fill=$(( pct * w / 100 ))
	printf -v bar '%*s' "$fill" ''
	printf -v rest '%*s' $(( w - fill )) ''
	printf -v out '\033[%d;%dH%s%s%s%s%s  %s%3d%%%s' $(( 13 + OY )) $(( 5 + OX )) \
		"$ACC" "${bar// /█}" "$EMP" "${rest// /█}" "$OFF" "$BRT" "$pct" "$OFF"
	printf -v l '\033[%d;%dH%s%-63.63s%s' $(( 14 + OY )) $(( 5 + OX )) "$TXT" "$item" "$OFF"
	out+=$l
	for (( i = 0; i < 5; i++ )); do
		printf -v l '\033[%d;%dH%s %-61.61s %s' $(( 17 + i + OY )) $(( 6 + OX )) "$TXT" "${last[i]:-}" "$OFF"
		out+=$l
	done
	printf '%s' "$out"
}

render() {
	local LC_ALL=C n=$1 title=$2 item=$2 line buf='' frac=0 i k checked=$SECONDS rc
	local -a last=()
	trap 'WINCHED=1' WINCH
	draw_step
	while :; do
		if IFS= read -r -t 1 line; then
			line=$buf$line buf=
		else
			rc=$?
			buf+=$line
			[ $rc -gt 128 ] || break
			line=
		fi
		if [ -n "$line" ]; then
			printf '%s\n' "$line" >> "$LOG"
			line=${line##*$'\r'}
			[[ $line == *$'\033'* ]] && line=$(printf '%s' "$line" | sed 's/\x1b[][][0-9;?]*[a-zA-Z]//g')
			line=${line//$'\t'/ }
			line=${line//[^[:print:]]/}
			if [[ $line == '@@% '* ]]; then
				read -r _ i k <<< "$line"
				[ "${k:-0}" -gt 0 ] && frac=$(( 1000 * i / k ))
			elif [[ $line == '@@ '* ]]; then
				item=${line#@@ }
			elif [[ $line =~ \(([0-9]+)/([0-9]+)\)\ (installing|upgrading|reinstalling|downgrading)\ (.*) ]]; then
				i=${BASH_REMATCH[1]} k=${BASH_REMATCH[2]} item=${BASH_REMATCH[4]}
				[ "$k" -gt 0 ] && frac=$(( 1000 * i / k ))
				last+=("$line")
			elif [ -n "$line" ]; then
				last+=("$line")
			fi
			[ ${#last[@]} -gt 5 ] && last=("${last[@]: -5}")
			frame
		fi
		if [ "$WINCHED" = 1 ] || [ $SECONDS -ne $checked ]; then
			checked=$SECONDS
			resized && draw_step
		fi
	done
	[ -n "$buf" ] && printf '%s\n' "$buf" >> "$LOG"
}

run_step() {
	local n=$1 title=$2 pid
	shift 2
	if [ $UI -ne 1 ]; then
		say "$title"
		"$@" > >(tee -a "$LOG") 2>&1
		pid=$!
	else
		"$@" < /dev/null > >(render "$n" "$title") 2>&1
		pid=$!
	fi
	while kill -0 "$pid" 2>/dev/null; do
		wait "$pid"
	done
}

check_environment() {
	[ "$(id -u)" -ne 0 ] || die "Run this as your normal user, not root."
	command -v pacman >/dev/null 2>&1 || die "pacman not found. Navi needs an Arch-based system."
	command -v sudo   >/dev/null 2>&1 || die "sudo is not installed. Install it and add your user to sudoers."
}

detect_init() {
	if [ -d /run/systemd/system ]; then
		INIT=systemd
	elif command -v rc-service >/dev/null 2>&1; then
		INIT=openrc
	elif command -v sv >/dev/null 2>&1; then
		INIT=runit
	elif command -v dinitctl >/dev/null 2>&1; then
		INIT=dinit
	elif command -v s6-rc >/dev/null 2>&1; then
		INIT=s6
	fi
	say "Init system: $INIT"
}

enable_service() {
	local sd=$1 orc=$2 rv=$3
	case $INIT in
	systemd)
		sudo systemctl enable --now "$sd.service" || warn "Could not enable $sd" ;;
	openrc)
		sudo rc-update add "$orc" default >/dev/null 2>&1
		sudo rc-service "$orc" start >/dev/null 2>&1 || warn "Could not start $orc (it may already run)" ;;
	runit)
		local dir
		for dir in /run/runit/service /etc/runit/runsvdir/default /var/service; do
			if [ -d "$dir" ] && [ -d "/etc/runit/sv/$rv" ]; then
				sudo ln -sf "/etc/runit/sv/$rv" "$dir/" && return 0
			fi
		done
		warn "Could not enable $rv (no runit service directory found)" ;;
	dinit)
		[ -e "/etc/dinit.d/$orc" ] || { warn "Could not enable $orc (no dinit service found)"; return 0; }
		[ -e "/etc/dinit.d/boot.d/$orc" ] && return 0
		sudo dinitctl enable "$orc" >/dev/null 2>&1 || warn "Could not start $orc" ;;
	s6)
		local n
		for n in "$orc" "$rv" ""; do
			[ -n "$n" ] && s6_has "$n" && break
		done
		[ -n "$n" ] || { warn "Could not enable $orc (no s6 service found)"; return 0; }
		if ! s6_enabled "$n"; then
			s6_on "$n"
			s6_apply
		fi
		sudo s6-rc -u change "$n" >/dev/null 2>&1 || warn "Could not start $n" ;;
	*)
		warn "Unknown init system: enable $sd yourself." ;;
	esac
}

S6_DEFAULT=/etc/s6/adminsv/default/contents.d

s6_new() {
	command -v s6 >/dev/null 2>&1 && sudo s6 set status >/dev/null 2>&1
}

s6_state() {
	sudo s6 set status 2>/dev/null | grep -m1 -e "^$1/" -e "^$1-srv/" | cut -d/ -f2
}

s6_has() {
	if s6_new; then
		[ -n "$(s6_state "$1")" ]
	else
		sudo s6-rc-db list all 2>/dev/null | grep -qx "$1"
	fi
}

s6_enabled() {
	if s6_new; then
		[ "$(s6_state "$1")" = active ]
	else
		[ -e "$S6_DEFAULT/$1" ]
	fi
}

s6_on() {
	if s6_new; then
		sudo s6 set enable "$1" >/dev/null 2>&1
	else
		sudo mkdir -p "$S6_DEFAULT" && sudo touch "$S6_DEFAULT/$1"
	fi
}

s6_off() {
	if s6_new; then
		sudo s6 set disable "$1" >/dev/null 2>&1
	else
		sudo rm -f "$S6_DEFAULT/$1"
	fi
}

s6_apply() {
	if s6_new; then
		sudo s6 set commit >/dev/null 2>&1 && sudo s6 live install >/dev/null 2>&1
	else
		sudo s6-db-reload >/dev/null 2>&1
	fi || warn "Could not update s6's startup list"
}

arch_repos() {
	[ "$(distro_id)" = artix ] || return 0
	grep -q '^\[extra\]' /etc/pacman.conf && return 0
	say "Turning on Arch's repositories for Artix"
	sudo pacman -S --needed --noconfirm artix-archlinux-support || {
		warn "Could not turn on Arch's repositories; some programs may be missing."
		return 0
	}
	printf '\n[extra]\nInclude = /etc/pacman.d/mirrorlist-arch\n' | sudo tee -a /etc/pacman.conf >/dev/null
	sudo pacman-key --populate archlinux >/dev/null 2>&1
	sudo pacman -Sy --noconfirm || warn "Could not read Arch's repositories."
}

network_manager() {
	local s others=() dir
	case $INIT in
	openrc)
		for s in connmand connman wicd dhcpcd; do
			rc-update show default 2>/dev/null | grep -qw "$s" && others+=("$s")
		done ;;
	runit)
		for dir in /run/runit/service /etc/runit/runsvdir/default /var/service; do
			[ -d "$dir" ] || continue
			for s in connmand wicd dhcpcd; do
				[ -e "$dir/$s" ] && others+=("$s")
			done
			break
		done ;;
	dinit)
		for s in connmand wicd dhcpcd; do
			[ -e "/etc/dinit.d/boot.d/$s" ] && others+=("$s")
		done ;;
	s6)
		for s in connmand wicd dhcpcd; do
			s6_enabled "$s" && others+=("$s")
		done ;;
	esac
	if [ "${#others[@]}" -eq 0 ]; then
		enable_service NetworkManager NetworkManager NetworkManager
		return 0
	fi
	for s in "${others[@]}"; do
		case $INIT in
		openrc) sudo rc-update del "$s" default >/dev/null 2>&1 ;;
		runit) sudo rm -f "$dir/$s" ;;
		dinit) sudo rm -f "/etc/dinit.d/boot.d/$s" ;;
		s6) s6_off "$s" ;;
		esac
	done
	case $INIT in
	openrc) sudo rc-update add NetworkManager default >/dev/null 2>&1 ;;
	runit) [ -d /etc/runit/sv/NetworkManager ] && sudo ln -sf /etc/runit/sv/NetworkManager "$dir/" ;;
	dinit) [ -e /etc/dinit.d/NetworkManager ] && sudo ln -sf /etc/dinit.d/NetworkManager /etc/dinit.d/boot.d/NetworkManager ;;
	s6)
		s6_has NetworkManager && s6_on NetworkManager
		s6_apply ;;
	esac
	NETSWITCH=${others[*]}
}

update_system() {
	[ "${NAVI_SKIP_UPDATE:-0}" = 1 ] && return 0
	sudo pacman -Syu --noconfirm || warn "System update failed, continuing."
	arch_repos
}

install_packages() {
	local avail=() p
	while read -r p; do
		case $p in ''|'#'*) continue ;; esac
		[ "$p" = gvim ] && ! pacman -Si gvim >/dev/null 2>&1 && p=vim
		[ -z "$(pacman -T "$p")" ] && continue
		if pacman -Si "$p" >/dev/null 2>&1; then
			avail+=("$p")
		else
			MISSING+=("$p")
		fi
	done < "$NAVI_DIR/packages.txt"

	case $INIT in
	openrc|runit|dinit|s6)
		for p in networkmanager cups chrony elogind bluez; do
			pacman -Si "$p-$INIT" >/dev/null 2>&1 && avail+=("$p-$INIT")
		done ;;
	esac

	if [[ " ${avail[*]} " == *" gvim "* ]] && pacman -Q vim >/dev/null 2>&1; then
		sudo pacman -Rdd --noconfirm vim
	fi

	if ! sudo pacman -S --needed --noconfirm "${avail[@]}"; then
		warn "Batch install failed, trying packages one at a time."
		for p in "${avail[@]}"; do
			sudo pacman -S --needed --noconfirm "$p" || MISSING+=("$p")
		done
	fi
	command -v vim >/dev/null 2>&1 || sudo pacman -S --needed --noconfirm vim
}

setup_services() {
	say "Enabling services"
	[ "$INIT" = s6 ] && s6_new && sudo s6 repository sync >/dev/null 2>&1
	if [ "$INIT" != systemd ]; then
		enable_service dbus dbus dbus
		enable_service elogind elogind elogind
	fi
	network_manager
	enable_service cups cupsd cupsd
	enable_service bluetooth bluetoothd bluetoothd
	local chrony_rc=chronyd
	[ -e /etc/init.d/chrony ] && chrony_rc=chrony
	enable_service chronyd "$chrony_rc" chrony
}

setup_groups() {
	say "Adding $USER to the video and audio groups"
	sudo usermod -aG video,audio "$USER"
}

install_sources() {
	say "Building dwm, dwmblocks, st, slock and rofi"
	mkdir -p "$HOME/.local/src"
	local d n=0
	for d in dwm dwmblocks st slock rofi; do
		say "Building $d"
		progress $n 5
		n=$(( n + 1 ))
		if [ -d "$HOME/.local/src/$d" ]; then
			mkdir -p "$BACKUP/src"
			mv "$HOME/.local/src/$d" "$BACKUP/src/$d"
		fi
		cp -r "$NAVI_DIR/src/$d" "$HOME/.local/src/$d"
		( cd "$HOME/.local/src/$d" && make clean >/dev/null 2>&1; make && sudo make install ) \
			|| BUILD_FAILED+=("$d")
	done
}

install_mutt_wizard() {
	command -v mw >/dev/null 2>&1 && return 0
	say "Installing mutt-wizard (not configured, run: mw -a you@example.com)"
	local dir="$HOME/.local/src/mutt-wizard"
	[ -d "$dir" ] || git clone --depth 1 https://github.com/LukeSmithxyz/mutt-wizard "$dir" \
		|| { warn "Could not download mutt-wizard."; return 1; }
	( cd "$dir" && sudo make install ) || warn "mutt-wizard install failed."
}

install_file() {
	local src=$1 dst=$2 rel
	if [ -e "$dst" ] && ! cmp -s "$src" "$dst"; then
		rel=${dst#"$HOME"/}
		mkdir -p "$BACKUP/$(dirname "$rel")"
		cp -a "$dst" "$BACKUP/$rel"
	fi
	mkdir -p "$(dirname "$dst")"
	cp -p "$src" "$dst"
}

install_dotfiles() {
	say "Installing configs (existing files are saved in $BACKUP)"
	mkdir -p "$HOME/Documents" "$HOME/Music" "$HOME/.config/mpd/playlists"
	[ -e "$HOME/.config/mpd/state" ] || touch "$HOME/.config/mpd/state"
	other_desktop_present && say "Another desktop is installed, so GTK theme settings are left alone"

	local f dst
	while IFS= read -r -d '' f; do
		f=${f#"$NAVI_DIR"/}
		dst=$(navi_dest "$f") || continue
		install_file "$NAVI_DIR/$f" "$dst"
	done < <(find "$NAVI_DIR/dotfiles" "$NAVI_DIR/docs" "$NAVI_DIR/wallpapers" "$NAVI_DIR/themes" -type f -print0)
	chmod +x "$HOME/.xinitrc"

	if cmp -s "$HOME/.config/mimeapps.list" "$NAVI_DIR/system/navi-mimeapps.list"; then
		mkdir -p "$BACKUP/.config"
		mv "$HOME/.config/mimeapps.list" "$BACKUP/.config/mimeapps.list"
	fi
	if [ -e "$HOME/.config/navi-mimeapps.list" ]; then
		mkdir -p "$BACKUP/.config"
		mv "$HOME/.config/navi-mimeapps.list" "$BACKUP/.config/navi-mimeapps.list"
	fi
	local lfd="$HOME/.local/share/applications/lf.desktop"
	if [ -f /usr/share/applications/lf.desktop ] && { [ ! -e "$lfd" ] || grep -q '^NotShowIn=navi;' "$lfd"; }; then
		sed '/^\[Desktop Entry\]/a NotShowIn=navi;' /usr/share/applications/lf.desktop > "$lfd"
	fi
	if command -v update-desktop-database >/dev/null 2>&1; then
		update-desktop-database "$HOME/.local/share/applications"
	fi
}

install_system_files() {
	say "Installing system files"

	sudo install -Dm644 "$NAVI_DIR/system/30-touchpad.conf" /etc/X11/xorg.conf.d/30-touchpad.conf
	sudo install -Dm644 "$NAVI_DIR/system/navi-mimeapps.list" /etc/xdg/navi-mimeapps.list

	if [ -d /usr/share/fonts/misc ] && command -v mkfontscale >/dev/null 2>&1; then
		sudo mkfontscale /usr/share/fonts/misc
		sudo mkfontdir /usr/share/fonts/misc
	fi

	local tmp rb po
	rb=$(command -v reboot); po=$(command -v poweroff)
	if [ -n "$rb" ] && [ -n "$po" ]; then
		tmp=$(mktemp)
		printf '%s ALL=(ALL) NOPASSWD: %s, %s\n' "$USER" "$rb" "$po" > "$tmp"
		if sudo visudo -cf "$tmp" >/dev/null 2>&1; then
			sudo install -m440 "$tmp" /etc/sudoers.d/navi
		else
			warn "Could not validate the sudoers rule, skipped."
		fi
		rm -f "$tmp"
	fi

	tmp=$(mktemp)
	printf '[Desktop Entry]\nName=Navi\nComment=Navi dwm session\nExec=%s/.xinitrc\nType=Application\n' "$HOME" > "$tmp"
	sudo install -Dm644 "$tmp" /usr/share/xsessions/navi.desktop
	rm -f "$tmp"
}

set_shell() {
	command -v zsh >/dev/null 2>&1 || return 0
	[ -e "$HOME/.config/navi/zsh-set" ] && return 0
	mkdir -p "$HOME/.config/navi"
	: > "$HOME/.config/navi/use-zsh"
	: > "$HOME/.config/navi/zsh-set"
}

has_display_manager() {
	[ -e /etc/systemd/system/display-manager.service ] && return 0
	local dm
	for dm in sddm gdm lightdm lxdm ly ly-dm greetd slim; do
		command -v "$dm" >/dev/null 2>&1 && return 0
	done
	return 1
}

setup_autostart() {
	local sh f
	sh=$(getent passwd "$USER" | cut -d: -f7)
	case $sh in
	*/bash) f="$HOME/.bash_profile" ;;
	*/zsh) f="$HOME/.zprofile" ;;
	*) return 0 ;;
	esac
	has_display_manager && return 0
	AUTOSTART=1
	grep -qs 'navi-autostart' "$f" && return 0
	case $sh in
	*/bash) [ -e "$f" ] || printf '[[ -f ~/.bashrc ]] && . ~/.bashrc\n' > "$f" ;;
	esac
	printf '\n# navi-autostart\nif [ -z "$DISPLAY" ] && [ "$XDG_VTNR" = "1" ]; then exec startx; fi\n' >> "$f"
}

build_aur() {
	local pkg=$1 url dir rc=0
	url="https://aur.archlinux.org/$pkg.git"
	dir=$(mktemp -d) || return 1
	git clone --depth 1 "$url" "$dir/pkg" || rc=1
	if [ $rc -eq 0 ]; then
		( cd "$dir/pkg" && makepkg -si --noconfirm ) || rc=1
	fi
	rm -rf "$dir"
	return $rc
}

aur_get() {
	local cmd=$1 pkg=$2
	command -v "$cmd" >/dev/null 2>&1 && return 0
	if pacman -Si "$pkg" >/dev/null 2>&1; then
		sudo pacman -S --needed --noconfirm "$pkg"
	elif command -v yay >/dev/null 2>&1; then
		yay -S --needed --noconfirm "$pkg"
	fi
	command -v "$cmd" >/dev/null 2>&1 || MISSING+=("$pkg")
}

install_aur() {
	local id="" laptop=0
	[ -r /etc/os-release ] && id=$(. /etc/os-release; echo "${ID:-}")
	compgen -G '/sys/class/power_supply/BAT*' >/dev/null && laptop=1
	if [ "$id" = parabola ]; then
		MISSING+=(yay abook simple-mtpfs tremc)
		[ $laptop -eq 1 ] && MISSING+=(battop-bin)
		return 0
	fi

	say "Installing programs from the AUR"
	if ! command -v yay >/dev/null 2>&1; then
		if pacman -Si yay >/dev/null 2>&1; then
			sudo pacman -S --needed --noconfirm yay
		else
			build_aur yay-bin
		fi
	fi
	command -v yay >/dev/null 2>&1 || MISSING+=(yay)

	aur_get abook abook
	aur_get simple-mtpfs simple-mtpfs
	aur_get tremc tremc
	[ $laptop -eq 1 ] && aur_get battop battop-bin
	return 0
}

record_install() {
	mkdir -p "$HOME/.config/navi"
	printf '%s\n' "$NAVI_DIR" > "$HOME/.config/navi/repo"
	git -C "$NAVI_DIR" rev-parse HEAD > "$HOME/.config/navi/version" 2>/dev/null \
		|| rm -f "$HOME/.config/navi/version"
}

next_lines() {
	[ -n "$NETSWITCH" ] && printf '%s\n' "Networking switches from $NETSWITCH to NetworkManager when you restart." \
		"On Wi-Fi, connect again with Super+n after restarting."
	if has_display_manager; then
		printf '%s\n' "Log out, then pick Navi on your login screen."
	else
		printf '%s\n' "Type startx and press Enter to start Navi."
		[ $AUTOSTART -eq 1 ] && printf '%s\n' "You only need to do this once. After this, Navi starts on its own" \
			"when you log in on tty1."
	fi
	return 0
}

summary() {
	local w
	printf '\nNavi%s is installed.\n' "${VERSION:+ $VERSION}"
	[ "${#MISSING[@]}" -gt 0 ] && printf 'Could not install: %s\n' "${MISSING[*]}"
	[ "${#BUILD_FAILED[@]}" -gt 0 ] && printf 'Could not build: %s\n' "${BUILD_FAILED[*]}"
	for w in "${WARNINGS[@]}"; do
		printf '%s\n' "$w"
	done
	[ -d "$BACKUP" ] && printf 'Your old configs are in %s\n' "${BACKUP/#$HOME/\~}"
	next_lines
	printf 'Full log: %s\n\n' "${LOG/#$HOME/\~}"
}

FIN=() NEXT=()
add_fin() {
	local mark=$1 pre=$2 line first=1
	while IFS= read -r line; do
		if [ $first -eq 1 ]; then
			FIN+=("$mark|$pre$line")
			first=0
		else
			FIN+=("    |$pre$line")
		fi
	done < <(printf '%s\n' "$3" | fold -s -w 60)
}
draw_finish() {
	local r=13 i h
	h=$(( 18 + ${#FIN[@]} + ${#NEXT[@]} ))
	fit $h || return 0
	head
	put 11 "$BRT" "Navi${VERSION:+ $VERSION} is installed."
	for i in "${FIN[@]}"; do
		at $r 5; printf '%s %s%.61s%s' "${i%%|*}" "$TXT" "${i#*|}" "$OFF"
		r=$(( r + 1 ))
	done
	r=$(( r + 1 ))
	put $r "$BRT" "${NEXT[0]}"
	for i in "${NEXT[@]:1}"; do
		r=$(( r + 1 ))
		put $r "$DIM" "$i"
	done
	put $(( r + 1 )) "$DIM" "Press Super+F1 any time for the Navi guide."
	put $(( r + 3 )) "$FNT" "$RULE"
	put $(( r + 5 )) "$SEL" " Done "
	at $(( r + 5 )) 21; printf '%sFull log: %s%s' "$FNT" "${LOG/#$HOME/\~}" "$OFF"
}

finish() {
	local w ok="${ACC}[ok]${OFF}" bad="${BAD}[!!]${OFF}"
	if [ $UI -eq 1 ]; then
		if [ "${#MISSING[@]}" -eq 0 ]; then
			add_fin "$ok" "" "All $(package_count) packages installed"
		else
			add_fin "$bad" "" "Could not install: ${MISSING[*]}"
			add_fin "    " "$DIM" "Install them another way if you want them."
		fi
		if [ "${#BUILD_FAILED[@]}" -eq 0 ]; then
			add_fin "$ok" "" "dwm, st, dwmblocks, slock and rofi built"
		else
			add_fin "$bad" "" "Could not build: ${BUILD_FAILED[*]}"
		fi
		add_fin "$ok" "" "Configs copied"
		for w in "${WARNINGS[@]}"; do
			add_fin "$bad" "" "$w"
		done
		mapfile -t NEXT < <(next_lines)
		while read -rsn1 -t 0.05 _; do :; done
		draw_finish
		while wait_key draw_finish; do
			case $KEY in ''|q) break ;; esac
		done
		ui_end
	fi
	summary
}

setup_navi() {
	setup_services
	setup_groups
	install_mutt_wizard
	install_dotfiles
	install_system_files
	set_shell
	setup_autostart
	record_install
	navi_add_path
	"$HOME/.local/bin/navi-theme" --login
}

check_environment
trap cleanup EXIT
mkdir -p "$(dirname "$LOG")"
: > "$LOG"
ui_start
welcome
get_password
detect_init >> "$LOG"
run_step 1 "Updating the system" update_system
run_step 2 "Installing packages" install_packages
run_step 3 "Installing programs from the AUR" install_aur
run_step 4 "Building dwm, st, dwmblocks, slock and rofi" install_sources
run_step 5 "Setting up Navi" setup_navi
finish
