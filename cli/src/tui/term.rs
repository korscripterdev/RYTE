//! A shell in a pseudo-terminal, drawn from a VT100 screen model (ConPTY on Windows).

use anyhow::{Context, Result};
use crossterm::event::{KeyCode, KeyEvent, KeyModifiers};
use portable_pty::{native_pty_system, Child, CommandBuilder, MasterPty, PtySize};
use std::io::{Read, Write};
use std::sync::mpsc::{channel, Receiver};

pub struct Terminal {
    pub title: String,
    pub parser: vt100::Parser,
    master: Box<dyn MasterPty + Send>,
    writer: Box<dyn Write + Send>,
    child: Box<dyn Child + Send + Sync>,
    rx: Receiver<Vec<u8>>,
    pub exited: Option<u32>,
    pub scroll: usize,
    size: (u16, u16),
}

pub fn default_shell(configured: &str) -> String {
    if !configured.is_empty() {
        return configured.to_string();
    }
    if cfg!(windows) {
        if std::env::var_os("PATH").is_some_and(|p| std::env::split_paths(&p).any(|d| d.join("pwsh.exe").is_file())) {
            "pwsh.exe".into()
        } else {
            "powershell.exe".into()
        }
    } else {
        std::env::var("SHELL").unwrap_or_else(|_| "/bin/sh".into())
    }
}

impl Terminal {
    pub fn spawn(shell: &str, args: &[String], cwd: &std::path::Path, rows: u16, cols: u16, command: Option<&str>) -> Result<Terminal> {
        let pty = native_pty_system();
        let pair = pty.openpty(PtySize { rows: rows.max(2), cols: cols.max(10), pixel_width: 0, pixel_height: 0 }).context("could not open a terminal")?;
        let mut cmd = CommandBuilder::new(shell);
        if let Some(c) = command {
            // Run one command (a task, a file) and keep the shell open afterwards.
            if cfg!(windows) {
                cmd.args(["-NoExit", "-Command", c]);
            } else {
                cmd.args(["-c", &format!("{c}; echo; echo \"[exit $?]\"; exec {shell}")]);
            }
        } else {
            cmd.args(args);
        }
        cmd.cwd(cwd);
        cmd.env("TERM", "xterm-256color");
        cmd.env("COLORTERM", "truecolor");
        cmd.env("RYTE_TERMINAL", "1");
        let child = pair.slave.spawn_command(cmd).with_context(|| format!("could not start {shell}"))?;
        drop(pair.slave);
        let mut reader = pair.master.try_clone_reader()?;
        let writer = pair.master.take_writer()?;
        let (tx, rx) = channel();
        std::thread::spawn(move || {
            let mut buf = [0u8; 16384];
            while let Ok(n) = reader.read(&mut buf) {
                if n == 0 || tx.send(buf[..n].to_vec()).is_err() {
                    break;
                }
            }
        });
        let name = std::path::Path::new(shell).file_stem().map(|s| s.to_string_lossy().into_owned()).unwrap_or_else(|| shell.into());
        Ok(Terminal {
            title: command.map(|c| c.chars().take(24).collect()).unwrap_or(name),
            parser: vt100::Parser::new(rows.max(2), cols.max(10), 5000),
            master: pair.master,
            writer,
            child,
            rx,
            exited: None,
            scroll: 0,
            size: (rows, cols),
        })
    }

    /// Takes in whatever the shell printed; true when the screen changed.
    pub fn pump(&mut self) -> bool {
        let mut changed = false;
        while let Ok(bytes) = self.rx.try_recv() {
            self.parser.process(&bytes);
            changed = true;
        }
        if self.exited.is_none() {
            if let Ok(Some(status)) = self.child.try_wait() {
                self.exited = Some(status.exit_code());
                changed = true;
            }
        }
        changed
    }

    pub fn resize(&mut self, rows: u16, cols: u16) {
        let (rows, cols) = (rows.max(2), cols.max(10));
        if self.size != (rows, cols) {
            self.size = (rows, cols);
            self.parser.set_size(rows, cols);
            let _ = self.master.resize(PtySize { rows, cols, pixel_width: 0, pixel_height: 0 });
        }
    }

    pub fn write(&mut self, bytes: &[u8]) {
        self.scroll = 0;
        self.parser.set_scrollback(0);
        let _ = self.writer.write_all(bytes);
        let _ = self.writer.flush();
    }

    pub fn paste(&mut self, text: &str) {
        if self.parser.screen().bracketed_paste() {
            self.write(format!("\x1b[200~{text}\x1b[201~").as_bytes());
        } else {
            self.write(text.replace('\n', "\r").as_bytes());
        }
    }

    pub fn scroll_by(&mut self, delta: isize) {
        self.scroll = (self.scroll as isize + delta).clamp(0, 5000) as usize;
        self.parser.set_scrollback(self.scroll);
        self.scroll = self.parser.screen().scrollback();
    }

    pub fn kill(&mut self) {
        let _ = self.child.kill();
    }

    /// The bytes a key sends to a program in an xterm.
    pub fn key(&mut self, k: KeyEvent) {
        let app = self.parser.screen().application_cursor();
        let ctrl = k.modifiers.contains(KeyModifiers::CONTROL);
        let alt = k.modifiers.contains(KeyModifiers::ALT);
        let shift = k.modifiers.contains(KeyModifiers::SHIFT);
        let mods = 1 + u8::from(shift) + 2 * u8::from(alt) + 4 * u8::from(ctrl);
        let csi = |c: char| if mods > 1 { format!("\x1b[1;{mods}{c}") } else if app { format!("\x1bO{c}") } else { format!("\x1b[{c}") };
        let tilde = |n: u8| if mods > 1 { format!("\x1b[{n};{mods}~") } else { format!("\x1b[{n}~") };
        let bytes: Vec<u8> = match k.code {
            KeyCode::Char(c) if ctrl => {
                let l = c.to_ascii_lowercase();
                match l {
                    'a'..='z' => vec![l as u8 - b'a' + 1],
                    ' ' | '@' | '2' => vec![0],
                    '[' | '3' => vec![27],
                    '\\' | '4' => vec![28],
                    ']' | '5' => vec![29],
                    '^' | '6' => vec![30],
                    '_' | '-' | '7' | '/' => vec![31],
                    _ => c.to_string().into_bytes(),
                }
            }
            KeyCode::Char(c) => {
                let mut v = if alt { vec![27] } else { Vec::new() };
                v.extend(c.to_string().into_bytes());
                v
            }
            KeyCode::Enter => if alt { b"\x1b\r".to_vec() } else { b"\r".to_vec() },
            KeyCode::Tab => b"\t".to_vec(),
            KeyCode::BackTab => b"\x1b[Z".to_vec(),
            KeyCode::Backspace => if alt { b"\x1b\x7f".to_vec() } else if ctrl { vec![8] } else { vec![127] },
            KeyCode::Esc => vec![27],
            KeyCode::Up => csi('A').into_bytes(),
            KeyCode::Down => csi('B').into_bytes(),
            KeyCode::Right => csi('C').into_bytes(),
            KeyCode::Left => csi('D').into_bytes(),
            KeyCode::Home => csi('H').into_bytes(),
            KeyCode::End => csi('F').into_bytes(),
            KeyCode::Insert => tilde(2).into_bytes(),
            KeyCode::Delete => tilde(3).into_bytes(),
            KeyCode::PageUp => tilde(5).into_bytes(),
            KeyCode::PageDown => tilde(6).into_bytes(),
            KeyCode::F(n) => match n {
                1..=4 => format!("\x1bO{}", ['P', 'Q', 'R', 'S'][n as usize - 1]).into_bytes(),
                5 => tilde(15).into_bytes(),
                6..=10 => tilde(n + 11).into_bytes(),
                11 | 12 => tilde(n + 12).into_bytes(),
                _ => Vec::new(),
            },
            _ => Vec::new(),
        };
        if !bytes.is_empty() {
            self.write(&bytes);
        }
    }
}

impl Drop for Terminal {
    fn drop(&mut self) {
        self.kill();
    }
}
