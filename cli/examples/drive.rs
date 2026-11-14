//! Test driver: runs a program in a pseudo-terminal, types a script of keys, prints the screen.
//! cargo run --example drive -- <script> <program> [args…]
//! Script lines: size W H · keys Ctrl+P Enter … · type text · wait MS · dump · cd DIR

use portable_pty::{native_pty_system, CommandBuilder, PtySize};
use std::io::{Read, Write};
use std::sync::{Arc, Mutex};
use std::time::Duration;

fn key(name: &str) -> Vec<u8> {
    let (mods, base) = match name.rsplit_once('+') {
        Some((m, b)) if !b.is_empty() => (m, b),
        _ => ("", name),
    };
    let ctrl = mods.contains("Ctrl");
    let alt = mods.contains("Alt");
    let shift = mods.contains("Shift");
    let code = 1 + u8::from(shift) + 2 * u8::from(alt) + 4 * u8::from(ctrl);
    let arrow = |c: char| if code > 1 { format!("\x1b[1;{code}{c}").into_bytes() } else { format!("\x1b[{c}").into_bytes() };
    let mut out = match base {
        "Enter" => b"\r".to_vec(),
        "Esc" => b"\x1b".to_vec(),
        "Tab" => if shift { b"\x1b[Z".to_vec() } else { b"\t".to_vec() },
        "Backspace" => vec![127],
        "Delete" => b"\x1b[3~".to_vec(),
        "Up" => arrow('A'),
        "Down" => arrow('B'),
        "Right" => arrow('C'),
        "Left" => arrow('D'),
        "Home" => arrow('H'),
        "End" => arrow('F'),
        "PageUp" => b"\x1b[5~".to_vec(),
        "PageDown" => b"\x1b[6~".to_vec(),
        "Space" => if ctrl { vec![0] } else { b" ".to_vec() },
        f if f.starts_with('F') && f.len() > 1 => {
            let n: u8 = f[1..].parse().unwrap();
            let s = match n {
                1..=4 => format!("\x1bO{}", ['P', 'Q', 'R', 'S'][n as usize - 1]),
                5 => "\x1b[15~".into(),
                6..=10 => format!("\x1b[{}~", n + 11),
                _ => format!("\x1b[{}~", n + 12),
            };
            if shift && n <= 4 {
                format!("\x1b[1;2{}", ['P', 'Q', 'R', 'S'][n as usize - 1]).into_bytes()
            } else if shift {
                s.replace('~', ";2~").into_bytes()
            } else {
                s.into_bytes()
            }
        }
        c if c.chars().count() == 1 => {
            let ch = c.chars().next().unwrap();
            if ctrl {
                match ch {
                    'a'..='z' => vec![ch as u8 - b'a' + 1],
                    '\\' => vec![28],
                    ']' => vec![29],
                    '/' | '_' | '7' => vec![31],
                    '`' | ' ' => vec![0],
                    _ => vec![ch as u8],
                }
            } else {
                c.as_bytes().to_vec()
            }
        }
        other => panic!("unknown key {other}"),
    };
    if alt && !matches!(base, "Up" | "Down" | "Left" | "Right" | "Home" | "End") {
        out.insert(0, 0x1b);
    }
    out
}

fn main() {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let script = std::fs::read_to_string(&args[0]).expect("script");
    let (mut w, mut h) = (110u16, 32u16);
    for line in script.lines() {
        if let Some(rest) = line.strip_prefix("size ") {
            let v: Vec<u16> = rest.split_whitespace().map(|x| x.parse().unwrap()).collect();
            (w, h) = (v[0], v[1]);
        }
    }
    let pair = native_pty_system().openpty(PtySize { rows: h, cols: w, pixel_width: 0, pixel_height: 0 }).unwrap();
    let mut cmd = CommandBuilder::new(&args[1]);
    cmd.args(&args[2..]);
    cmd.cwd(std::env::current_dir().unwrap());
    for (k, v) in std::env::vars() {
        cmd.env(k, v);
    }
    cmd.env("TERM", "xterm-256color");
    let mut child = pair.slave.spawn_command(cmd).unwrap();
    drop(pair.slave);
    let parser = Arc::new(Mutex::new(vt100::Parser::new(h, w, 0)));
    let mut reader = pair.master.try_clone_reader().unwrap();
    let mut writer = pair.master.take_writer().unwrap();
    let p2 = parser.clone();
    std::thread::spawn(move || {
        let mut buf = [0u8; 65536];
        while let Ok(n) = reader.read(&mut buf) {
            if n == 0 {
                break;
            }
            p2.lock().unwrap().process(&buf[..n]);
        }
    });
    // crossterm waits up to 2 s for an answer to its keyboard-protocol query, which this emulator never sends.
    std::thread::sleep(Duration::from_millis(2300));
    for line in script.lines() {
        let line = line.trim_end();
        if line.is_empty() || line.starts_with('#') || line.starts_with("size ") {
            continue;
        }
        let (cmd, rest) = line.split_once(' ').unwrap_or((line, ""));
        match cmd {
            "keys" => {
                for k in rest.split_whitespace() {
                    if writer.write_all(&key(k)).and_then(|_| writer.flush()).is_err() {
                        break; // the program has quit
                    }
                    std::thread::sleep(Duration::from_millis(60));
                }
            }
            "type" => {
                writer.write_all(rest.as_bytes()).unwrap();
                writer.flush().unwrap();
            }
            "paste" => {
                writer.write_all(format!("\x1b[200~{}\x1b[201~", rest.replace("\\n", "\n")).as_bytes()).unwrap();
                writer.flush().unwrap();
            }
            "wait" => std::thread::sleep(Duration::from_millis(rest.parse().unwrap())),
            "dump" => {
                std::thread::sleep(Duration::from_millis(250));
                let p = parser.lock().unwrap();
                let s = p.screen();
                println!("┌{}┐ {}", "─".repeat(w as usize), rest);
                for row in s.rows(0, w) {
                    println!("│{}{}│", row, " ".repeat((w as usize).saturating_sub(unicode_width::UnicodeWidthStr::width(row.as_str()))));
                }
                let (cy, cx) = s.cursor_position();
                println!("└{}┘ cursor {},{}", "─".repeat(w as usize), cx, cy);
            }
            other => panic!("unknown step {other}"),
        }
    }
    std::thread::sleep(Duration::from_millis(300));
    match child.try_wait() {
        Ok(Some(status)) => println!("exited: {}", status.exit_code()),
        _ => {
            let _ = child.kill();
            println!("still running (killed)");
        }
    }
}
