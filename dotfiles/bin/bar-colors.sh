#!/bin/sh

# shellcheck source=/dev/null
[ -f "$HOME/.config/navi/theme/colors.sh" ] && . "$HOME/.config/navi/theme/colors.sh"
BAR_TEXT=${navi_text:-#e8eaf0}
BAR_ACCENT=${navi_accent:-#b8567f}
BAR_MUTED=${navi_muted:-#4d2735}

BAR_STYLE=default BAR_LABELS='music cpu memory disk mail' BAR_CLOCK=time BAR_HIDDEN='cpu memory disk' BAR_PLACED=''
if [ -f "$HOME/.config/navi/appearance" ]; then
	while IFS='=' read -r bar_key bar_value; do
		bar_value=${bar_value#\'} bar_value=${bar_value%\'}
		case $bar_key in
			bar_right) BAR_STYLE=$bar_value ;;
			bar_numbers) [ "$bar_value" = on ] && BAR_LABELS='music cpu memory disk system-updates mail network volume battery' ;;
			bar_labels) BAR_LABELS=$bar_value ;;
			bar_clock) BAR_CLOCK=$bar_value ;;
			bar_left | bar_middle) BAR_PLACED="$BAR_PLACED $bar_value" ;;
			bar_hidden) BAR_HIDDEN=$bar_value ;;
		esac
	done < "$HOME/.config/navi/appearance"
fi

bar_placed() {
	case " $BAR_PLACED " in *" $1 "*) return 0 ;; esac
	return 1
}

case ${0##*/} in
	sb-dnd) bar_name=do-not-disturb ;;
	sb-navi-update) bar_name=navi-updates ;;
	sb-sys-updates) bar_name=system-updates ;;
	sb-mailbox) bar_name=mail ;;
	sb-internet) bar_name=network ;;
	sb-time) bar_name=clock ;;
	sb-help-icon) bar_name=help ;;
	power-icon) bar_name=power ;;
	*) bar_name=${0##*/sb-} ;;
esac
[ "$BAR_STYLE" = default ] && bar_placed "$bar_name" && BAR_STYLE=dots
case " $BAR_LABELS " in *" $bar_name "*) BAR_NUMBERS=on ;; *) BAR_NUMBERS=off ;; esac

bar_hidden() {
	case " $BAR_HIDDEN " in *" $1 "*) return 0 ;; esac
	return 1
}

bar_number() { [ "$BAR_NUMBERS" = on ] && printf '%s' "$1"; }

bar_light() {
	bar_rgb=${1#?}
	bar_r=${bar_rgb%????} bar_b=${bar_rgb#????} bar_g=${bar_rgb#??}
	bar_g=${bar_g%??}
	echo $(((0x$bar_r * 299 + 0x$bar_g * 587 + 0x$bar_b * 114) / 1000))
}

bar_readable() {
	bar_l=$(bar_light "$1")
	bar_t=$(($(bar_light "$BAR_TEXT") - bar_l)) bar_d=$(($(bar_light "${navi_base:-#0d0d12}") - bar_l))
	if [ "${bar_t#-}" -ge "${bar_d#-}" ]; then echo "$BAR_TEXT"; else echo "${navi_base:-#0d0d12}"; fi
}

bar_color() {
	case ${0##*/} in
		sb-cpu | sb-mailbox) echo "${navi_term3:-$BAR_ACCENT}" ;;
		sb-memory | sb-music) echo "${navi_term5:-$BAR_ACCENT}" ;;
		sb-disk | sb-internet | sb-bluetooth) echo "${navi_term4:-$BAR_ACCENT}" ;;
		sb-volume | sb-torrents) echo "${navi_term6:-$BAR_ACCENT}" ;;
		sb-battery) echo "${navi_term2:-$BAR_ACCENT}" ;;
		sb-recording) echo "${navi_term1:-#e5484d}" ;;
		sb-navi-update | sb-sys-updates | sb-dnd) echo "${navi_warn:-$BAR_ACCENT}" ;;
		*) echo "$BAR_ACCENT" ;;
	esac
}

bar_item() {
	if [ "$BAR_STYLE" = colored-boxes ]; then
		if [ -n "$1" ]; then
			bar_back=$(bar_color)
			printf '^b%s^^c%s^ %s ^d^' "$bar_back" "$(bar_readable "$bar_back")" "$1"
		fi
		[ -n "$2" ] && printf '^b%s^^c%s^ %s ^d^' "${navi_surface:-#1a1a22}" "$BAR_TEXT" "$2"
	else
		[ -n "$1" ] && printf '^c%s^%s^d^' "${4:-$BAR_ACCENT}" "$1"
		[ -n "$2" ] && printf '%s^c%s^%s^d^' "${1:+ }" "${3:-$BAR_TEXT}" "$2"
	fi
	echo
}

bar_divider() {
	[ "$BAR_STYLE" = default ] || return 0
	printf '\037^c%s^\342\200\211|\342\200\211^d^\n' "$BAR_MUTED"
}

bar_block() {
	[ "$BAR_STYLE" = default ] || { bar_item "$@"; return; }
	printf '^c%s^%s^d^' "${4:-$BAR_ACCENT}" "$1"
	[ -n "$2" ] && printf ' ^c%s^%s^d^' "${3:-$BAR_TEXT}" "$2"
	printf ' ^c%s^·^d^ \n' "$BAR_MUTED"
}

bar_button() {
	[ "$BAR_STYLE" = default ] || { bar_item "$@"; return; }
	printf '^c%s^ %s^d^%s \n' "$BAR_ACCENT" "$1" "${2:+ $2}"
}
