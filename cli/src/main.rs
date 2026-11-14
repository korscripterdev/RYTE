mod cli;
mod clipboard;
mod config;
mod highlight;
mod i18n;
mod i18n_table;
mod theme;
mod tools;
mod tui;

use anyhow::Result;
use clap::{CommandFactory, Parser};
use cli::{Cli, Cmd};
use std::io::IsTerminal;
use std::sync::atomic::{AtomicBool, Ordering};
use tools::*;

static NO_COLOR: AtomicBool = AtomicBool::new(false);

/// Colors in command output: only on a terminal, and never with --no-color or NO_COLOR.
pub fn color_enabled() -> bool {
    !NO_COLOR.load(Ordering::Relaxed) && std::env::var_os("NO_COLOR").is_none() && std::io::stdout().is_terminal()
}

fn main() {
    if let Err(e) = real_main() {
        eprintln!("ryte: {e:#}");
        std::process::exit(1);
    }
}

fn list_args() {
    fn walk(cmd: &clap::Command, path: &str, n: &mut usize) {
        for a in cmd.get_arguments() {
            if a.get_id() == "help" || a.get_id() == "version" && !path.is_empty() {
                continue;
            }
            let name = match (a.get_short(), a.get_long()) {
                (Some(s), Some(l)) => format!("-{s}, --{l}"),
                (None, Some(l)) => format!("--{l}"),
                (Some(s), None) => format!("-{s}"),
                (None, None) => format!("<{}>", a.get_id().as_str().to_uppercase()),
            };
            let help = a.get_help().map(|h| h.to_string()).unwrap_or_default();
            println!("{:<40} {help}", format!("{path} {name}").trim());
            *n += 1;
        }
        for sub in cmd.get_subcommands() {
            if sub.get_name() == "help" {
                continue;
            }
            let p = format!("{path} {}", sub.get_name()).trim().to_string();
            println!("{:<40} {}", p, sub.get_about().map(|h| h.to_string()).unwrap_or_default());
            *n += 1;
            walk(sub, &p, n);
        }
    }
    let mut n = 0;
    walk(&Cli::command(), "", &mut n);
    println!("\n{n} arguments and subcommands");
}

fn real_main() -> Result<()> {
    let cli = Cli::parse();
    NO_COLOR.store(cli.no_color, Ordering::Relaxed);
    if let Some(p) = &cli.settings {
        config::set_settings_path(p.clone());
    }
    let info = &cli.info;
    if info.list_args {
        list_args();
        return Ok(());
    }
    if info.list_commands || info.list_keybindings || matches!(cli.command, Some(Cmd::Commands | Cmd::Keys)) {
        i18n::init(cli.lang.as_deref());
    }
    if info.list_commands {
        return tui::print_commands();
    }
    if info.list_keybindings {
        return tui::print_keys();
    }
    if info.list_themes {
        theme::Theme::ids().iter().for_each(|(id, name)| println!("{id:<16} {name}"));
        return Ok(());
    }
    if info.list_languages {
        let mut names: Vec<_> = highlight::syntaxes().syntaxes().iter().map(|s| format!("{:<28} {}", s.name, s.file_extensions.join(" "))).collect();
        names.sort_by_key(|s| s.to_lowercase());
        names.iter().for_each(|n| println!("{n}"));
        return Ok(());
    }
    if info.list_settings {
        return settings_cmd::run(&cli::SettingsCmd::List { modified: false, category: None, json: false, keys: false }).map(|_| ());
    }
    if info.print_config {
        println!("{}", serde_json::to_string_pretty(&serde_json::Value::Object(config::load_user()?))?);
        return Ok(());
    }
    if info.where_ {
        println!("settings     {}", config::settings_path().display());
        println!("data         {}", config::data_dir().display());
        println!("this program {}", std::env::current_exe()?.display());
        println!("desktop app  {}", run::gui_path().map(|p| p.display().to_string()).unwrap_or_else(|| "not found".into()));
        return Ok(());
    }
    if info.about {
        println!("RYTE {} — terminal edition", env!("CARGO_PKG_VERSION"));
        println!("A keyboard-only IDE and command-line toolbox that shares its settings with the RYTE desktop app.");
        println!("https://github.com/korscripterdev/RYTE");
        return Ok(());
    }
    if info.install_path || info.uninstall_path {
        return run::install_path(info.uninstall_path);
    }

    let open_after = match &cli.command {
        None => None,
        Some(cmd) => match cmd {
            Cmd::Settings(s) => {
                if settings_cmd::run(s)? {
                    Some(vec![config::settings_path().display().to_string()])
                } else {
                    return Ok(());
                }
            }
            Cmd::Hex(a) => return bytes::hex(a),
            Cmd::Inspect(a) => return bytes::inspect(a),
            Cmd::Strings(a) => return bytes::strings(a),
            Cmd::Entropy(a) => return bytes::entropy_cmd(a),
            Cmd::Hash(a) => return bytes::hash(a),
            Cmd::Base64(a) => return text::base64(a),
            Cmd::Url(a) => return text::url(a),
            Cmd::Html(a) => return text::html(a),
            Cmd::Escape(a) => return text::escape(a),
            Cmd::Json(a) => return text::json(a),
            Cmd::Csv(a) => return text::csv(a),
            Cmd::Search(a) => return files::search(a),
            Cmd::Tree(a) => return files::tree(a),
            Cmd::Stat(a) => return text::stat(a),
            Cmd::Wc(a) => return text::wc(a),
            Cmd::Lines(a) => return text::lines(a),
            Cmd::Case(a) => return text::case(a),
            Cmd::Eol(a) => return text::eol(a),
            Cmd::Trim(a) => return text::trim(a),
            Cmd::Indent(a) => return text::indent(a),
            Cmd::Num(a) => return misc::num(a),
            Cmd::Calc(a) => return misc::calc_cmd(a),
            Cmd::Color(a) => return misc::color(a),
            Cmd::Uuid(a) => return misc::uuid(a),
            Cmd::Random(a) => return misc::random(a),
            Cmd::Time(a) => return misc::time(a),
            Cmd::Jwt(a) => return misc::jwt(a),
            Cmd::Lorem(a) => return text::lorem(a),
            Cmd::Diff(a) => {
                if !a.open {
                    return vcs::diff(a);
                }
                i18n::init(cli.lang.as_deref());
                return tui::run(tui::Options::from_cli(&cli, Vec::new(), Some((a.left.clone(), a.right.clone()))));
            }
            Cmd::Git(g) => return vcs::git(g),
            Cmd::Image(a) => return image::image(a),
            Cmd::Run(a) => return run::run(a),
            Cmd::Tasks(a) => return run::tasks_cmd(a),
            Cmd::New(a) => {
                if run::new_file(a)? {
                    Some(vec![a.file.display().to_string()])
                } else {
                    return Ok(());
                }
            }
            Cmd::Open(a) => Some(a.paths.clone()),
            Cmd::Gui(a) => return run::launch_gui(&a.paths, a.new_window, a.wait),
            Cmd::Completions(a) => return run::completions(a),
            Cmd::Doctor => return run::doctor(),
            Cmd::Themes => {
                theme::Theme::ids().iter().for_each(|(id, name)| println!("{id:<16} {name}"));
                return Ok(());
            }
            Cmd::Languages => {
                highlight::syntaxes().syntaxes().iter().for_each(|s| println!("{}", s.name));
                return Ok(());
            }
            Cmd::Commands => return tui::print_commands(),
            Cmd::Keys => return tui::print_keys(),
        },
    };

    let paths = open_after.unwrap_or_else(|| cli.paths.clone());
    if cli.ui.gui {
        return run::launch_gui(&paths, cli.ui.new_window, cli.ui.wait);
    }
    let diff = cli.ui.diff.as_ref().map(|v| (v[0].clone(), v[1].clone()));
    i18n::init(cli.lang.as_deref());
    tui::run(tui::Options::from_cli(&cli, paths, diff))
}
