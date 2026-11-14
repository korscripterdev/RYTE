//! The keyboard-only terminal IDE.

mod app;
mod buffer;
mod commands;
mod input;
mod term;
mod ui;

pub use app::Options;

use crate::cli::Cli;
use crate::i18n::tr;
use anyhow::Result;
use crossterm::event::{self, Event, KeyEventKind, KeyboardEnhancementFlags, PopKeyboardEnhancementFlags, PushKeyboardEnhancementFlags};
use crossterm::execute;
use crossterm::terminal::{self, EnterAlternateScreen, LeaveAlternateScreen};
use std::io::Write;
use std::path::PathBuf;
use std::time::Duration;

impl Options {
    pub fn from_cli(c: &Cli, paths: Vec<String>, diff: Option<(PathBuf, PathBuf)>) -> Options {
        let u = &c.ui;
        Options {
            paths,
            goto: u.goto.clone(),
            readonly: u.readonly,
            theme: u.theme.clone(),
            sidebar: !u.no_sidebar,
            panel: !u.no_panel,
            terminal: u.terminal,
            zen: u.zen,
            sidebar_width: u.sidebar_width,
            panel_height: u.panel_height,
            wrap: if u.wrap { Some(true) } else if u.no_wrap { Some(false) } else { None },
            tab_size: u.tab_size,
            line_numbers: u.line_numbers.clone(),
            whitespace: u.whitespace,
            exec: u.exec.clone(),
            diff,
            view: u.view.clone(),
            new_file: u.new_file,
            restore: !u.no_restore,
        }
    }
}

fn restore_terminal(enhanced: bool) {
    let mut out = std::io::stdout();
    if enhanced {
        let _ = execute!(out, PopKeyboardEnhancementFlags);
    }
    let _ = execute!(out, event::DisableBracketedPaste, LeaveAlternateScreen, crossterm::cursor::Show);
    let _ = terminal::disable_raw_mode();
}

pub fn run(opts: Options) -> Result<()> {
    use std::io::IsTerminal;
    if !std::io::stdout().is_terminal() {
        anyhow::bail!("the terminal IDE needs a terminal; for scripts use a subcommand (ryte --help)");
    }
    // Reading standard input for "-" happens before the terminal is taken over.
    let mut app = app::App::new(opts);
    terminal::enable_raw_mode()?;
    let mut out = std::io::stdout();
    execute!(out, EnterAlternateScreen, event::EnableBracketedPaste)?;
    // Terminals that support it report Ctrl+Shift combinations and Esc unambiguously.
    let enhanced = terminal::supports_keyboard_enhancement().unwrap_or(false)
        && execute!(out, PushKeyboardEnhancementFlags(KeyboardEnhancementFlags::DISAMBIGUATE_ESCAPE_CODES)).is_ok();
    app.keyboard_enhanced = enhanced;
    // Leave the terminal usable even if something panics.
    let hook = std::panic::take_hook();
    std::panic::set_hook(Box::new(move |info| {
        restore_terminal(enhanced);
        hook(info);
    }));
    let backend = ratatui::backend::CrosstermBackend::new(std::io::stdout());
    let mut tui = ratatui::Terminal::new(backend)?;
    let result = event_loop(&mut tui, &mut app);
    app.save_session();
    restore_terminal(enhanced);
    result
}

fn event_loop(tui: &mut ratatui::Terminal<ratatui::backend::CrosstermBackend<std::io::Stdout>>, app: &mut app::App) -> Result<()> {
    let mut dirty = true;
    loop {
        for t in &mut app.terminals {
            dirty |= t.pump();
        }
        if dirty {
            tui.draw(|f| ui::draw(f, app))?;
            if let Some(seq) = app.osc52.take() {
                // Clipboard through the terminal (works over SSH).
                let mut out = std::io::stdout();
                let _ = out.write_all(seq.as_bytes());
                let _ = out.flush();
            }
            dirty = false;
        }
        if app.quit {
            return Ok(());
        }
        if event::poll(Duration::from_millis(if app.terminals.is_empty() { 250 } else { 16 }))? {
            loop {
                match event::read()? {
                    Event::Key(k) if k.kind != KeyEventKind::Release => app.key(k),
                    Event::Paste(text) => app.paste_event(text),
                    Event::Resize(..) => {}
                    _ => {}
                }
                dirty = true;
                // Handle everything already waiting before drawing again (fast typing, pastes).
                if !event::poll(Duration::ZERO)? || app.quit {
                    break;
                }
            }
        } else if app.message.as_ref().is_some_and(|(_, at, _)| at.elapsed().as_secs() == 5) {
            dirty = true;
        }
    }
}

pub fn print_commands() -> Result<()> {
    for menu in commands::MENUS {
        println!("{}", tr(menu));
        for c in commands::COMMANDS.iter().filter(|c| c.menu == *menu) {
            println!("  {:<26} {:<36} {}", c.id, tr(c.title), c.keys.join(", "));
        }
    }
    println!("\nryte --exec <id> runs a command at start, e.g. ryte --exec view.zen file.txt");
    Ok(())
}

pub fn print_keys() -> Result<()> {
    let mut rows: Vec<(String, &str)> = commands::COMMANDS.iter().flat_map(|c| c.keys.iter().map(move |k| (k.to_string(), c.title))).collect();
    rows.sort();
    for (k, title) in rows {
        println!("{k:<20} {}", tr(title));
    }
    Ok(())
}
