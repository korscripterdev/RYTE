#!/usr/bin/env bash
# Starts the RYTE build menu (ryte-build) on macOS and Linux. Used by macos-build.command and
# debian-build.sh. The menu is a small Rust program: a prebuilt copy in build-tools/bin is used
# when present, otherwise it is compiled once with cargo (Rust is offered for install if missing).
set -u
cd "$(dirname "$0")/.."
for bin in build-tools/bin/ryte-build cli/target/release/ryte-build; do
	if [ -x "$bin" ]; then
		exec "$bin" "$@"
	fi
done
CARGO="$(command -v cargo || true)"
[ -z "$CARGO" ] && [ -x "$HOME/.cargo/bin/cargo" ] && CARGO="$HOME/.cargo/bin/cargo"
if [ -z "$CARGO" ]; then
	echo "The build menu is compiled with Rust once, and Rust is not installed."
	if [ "$(uname)" = Darwin ] && command -v brew >/dev/null; then
		INSTALL="brew install rust"
	else
		INSTALL="curl --proto '=https' --tlsv1.2 -sSf https://sh.rustup.rs | sh -s -- -y"
	fi
	printf 'Install Rust now with: %s ? [y/n] ' "$INSTALL"
	read -r answer
	case "$answer" in
		y|Y|yes) sh -c "$INSTALL" || { echo "Installing Rust failed. Get it from https://rustup.rs"; exit 1; } ;;
		*) echo "Get Rust from https://rustup.rs, then run this again."; exit 1 ;;
	esac
	CARGO="$(command -v cargo || echo "$HOME/.cargo/bin/cargo")"
fi
exec "$CARGO" run --quiet --release --manifest-path cli/Cargo.toml --bin ryte-build -- "$@"
