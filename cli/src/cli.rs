//! Every command-line argument `ryte` takes. Without a subcommand it opens the terminal IDE.

use clap::{Args, Parser, Subcommand, ValueEnum};
use std::path::PathBuf;

#[derive(Parser, Debug)]
#[command(
    name = "ryte",
    version,
    about = "RYTE in the terminal: a keyboard-only IDE and a command-line toolbox",
    long_about = "RYTE in the terminal.\n\nWithout a subcommand, `ryte [FILES…]` opens the keyboard-only terminal IDE (F1 shows every command, \
F10 opens the menus). With a subcommand it works like a regular command-line tool, so it fits in scripts and pipes.\n\n\
Settings are shared with the RYTE desktop app.",
    args_conflicts_with_subcommands = true,
    max_term_width = 110
)]
pub struct Cli {
    /// Files or folders to open; `file:line` and `file:line:column` jump there. `-` reads standard input
    pub paths: Vec<String>,

    #[command(subcommand)]
    pub command: Option<Cmd>,

    #[command(flatten)]
    pub ui: UiArgs,

    #[command(flatten)]
    pub info: InfoArgs,

    /// Display language (en, ko, ja, zh_CN, zh_TW, es, fr, de, ru, pt_BR)
    #[arg(long, global = true, value_name = "CODE")]
    pub lang: Option<String>,

    /// Use this settings.json instead of the one shared with the desktop app
    #[arg(long, global = true, value_name = "FILE")]
    pub settings: Option<PathBuf>,

    /// Plain output without colors
    #[arg(long, global = true)]
    pub no_color: bool,

    /// Say more about what is happening
    #[arg(short = 'v', long, global = true)]
    pub verbose: bool,
}

#[derive(Args, Debug, Default)]
pub struct UiArgs {
    /// Go to a line (and column) in the first file: 42 or 42:7
    #[arg(short = 'g', long, value_name = "LINE[:COL]")]
    pub goto: Option<String>,
    /// Open files read-only
    #[arg(short = 'r', long)]
    pub readonly: bool,
    /// Color theme: ryte-oled, ryte-midnight, ryte-glass, ryte-daylight or terminal
    #[arg(long, value_name = "ID")]
    pub theme: Option<String>,
    /// Start with the side bar hidden
    #[arg(long)]
    pub no_sidebar: bool,
    /// Start with the bottom panel hidden
    #[arg(long)]
    pub no_panel: bool,
    /// Open a terminal in the bottom panel at start
    #[arg(long)]
    pub terminal: bool,
    /// Zen mode: only the editor
    #[arg(long)]
    pub zen: bool,
    /// Side bar width in columns
    #[arg(long, value_name = "COLUMNS")]
    pub sidebar_width: Option<u16>,
    /// Bottom panel height in rows
    #[arg(long, value_name = "ROWS")]
    pub panel_height: Option<u16>,
    /// Wrap long lines
    #[arg(long, conflicts_with = "no_wrap")]
    pub wrap: bool,
    /// Do not wrap long lines
    #[arg(long)]
    pub no_wrap: bool,
    /// Tab size for this session
    #[arg(long, value_name = "N")]
    pub tab_size: Option<usize>,
    /// Line numbers: on, off or relative
    #[arg(long, value_name = "MODE")]
    pub line_numbers: Option<String>,
    /// Show spaces and tabs
    #[arg(long)]
    pub whitespace: bool,
    /// Run a command at start (see --list-commands); repeat for more
    #[arg(long = "exec", value_name = "COMMAND")]
    pub exec: Vec<String>,
    /// Compare two files side by side
    #[arg(short = 'd', long, num_args = 2, value_names = ["LEFT", "RIGHT"])]
    pub diff: Option<Vec<PathBuf>>,
    /// Open the files as: text, hex, image or binary
    #[arg(long, value_name = "VIEW")]
    pub view: Option<String>,
    /// Start with a new untitled file
    #[arg(long)]
    pub new_file: bool,
    /// Open in the RYTE desktop app instead of the terminal
    #[arg(long)]
    pub gui: bool,
    /// With --gui: open a new window
    #[arg(long)]
    pub new_window: bool,
    /// With --gui: wait until the window is closed
    #[arg(short = 'w', long)]
    pub wait: bool,
    /// Do not restore the last session
    #[arg(long)]
    pub no_restore: bool,
}

#[derive(Args, Debug, Default)]
pub struct InfoArgs {
    /// List every terminal IDE command with its key
    #[arg(long)]
    pub list_commands: bool,
    /// List the key bindings
    #[arg(long)]
    pub list_keybindings: bool,
    /// List the color themes
    #[arg(long)]
    pub list_themes: bool,
    /// List the languages with syntax highlighting
    #[arg(long)]
    pub list_languages: bool,
    /// List every setting with its current value
    #[arg(long)]
    pub list_settings: bool,
    /// List every argument and subcommand ryte accepts
    #[arg(long)]
    pub list_args: bool,
    /// Show where settings, data and the desktop app are
    #[arg(long = "where")]
    pub where_: bool,
    /// Print the settings that differ from the defaults as JSON
    #[arg(long)]
    pub print_config: bool,
    /// About RYTE
    #[arg(long)]
    pub about: bool,
    /// Make `ryte` available in new terminals (adds it to PATH)
    #[arg(long)]
    pub install_path: bool,
    /// Undo --install-path
    #[arg(long)]
    pub uninstall_path: bool,
}

#[derive(Subcommand, Debug)]
pub enum Cmd {
    /// Read and change settings shared with the desktop app
    #[command(subcommand)]
    Settings(SettingsCmd),
    /// Hex dump of a file
    Hex(HexArgs),
    /// What an executable or library contains (ELF, PE, Mach-O)
    Inspect(InspectArgs),
    /// Printable strings in a binary file
    Strings(StringsArgs),
    /// Entropy of a file, whole and per block
    Entropy(EntropyArgs),
    /// Checksums (MD5, SHA-1, SHA-256, SHA-512)
    Hash(HashArgs),
    /// Base64 encode or decode
    Base64(CodecArgs),
    /// URL (percent) encode or decode
    Url(CodecArgs),
    /// HTML entity encode or decode
    Html(CodecArgs),
    /// Escape text for JSON, regular expressions, shells or C strings
    Escape(EscapeArgs),
    /// Format, minify, validate or query JSON
    Json(JsonArgs),
    /// Show, sort, filter and summarize CSV / TSV
    Csv(CsvArgs),
    /// Search files (and replace)
    Search(SearchArgs),
    /// Folder tree
    Tree(TreeArgs),
    /// Size, lines, encoding, line endings and language of files
    Stat(StatArgs),
    /// Count lines, words, characters and bytes
    Wc(WcArgs),
    /// Sort, deduplicate, reverse and clean up lines
    Lines(LinesArgs),
    /// Change case: upper, lower, title, snake, kebab, camel, pascal, constant
    Case(CaseArgs),
    /// Check or convert line endings
    Eol(EolArgs),
    /// Remove trailing whitespace and fix the final newline
    Trim(TrimArgs),
    /// Convert indentation between tabs and spaces
    Indent(IndentArgs),
    /// Number in decimal, hexadecimal, binary and octal
    Num(NumArgs),
    /// Evaluate a math expression
    Calc(CalcArgs),
    /// Convert a color between hex, rgb and hsl
    Color(ColorArgs),
    /// Random UUIDs
    Uuid(UuidArgs),
    /// Random bytes or passwords
    Random(RandomArgs),
    /// Unix time and dates
    Time(TimeArgs),
    /// Decode a JSON Web Token (does not verify it)
    Jwt(JwtArgs),
    /// Placeholder text
    Lorem(LoremArgs),
    /// Compare two files
    Diff(DiffArgs),
    /// Git status, log, diff, branches and blame
    #[command(subcommand)]
    Git(GitCmd),
    /// Show an image as colored text (or describe it)
    Image(ImageArgs),
    /// Run a file or the project (cargo, npm, python, make, go …)
    Run(RunArgs),
    /// List the project's scripts and tasks, or run one
    Tasks(TasksArgs),
    /// Create a file, optionally from a template
    New(NewArgs),
    /// Open files in the terminal IDE (the same as `ryte FILES`)
    Open(OpenArgs),
    /// Open the RYTE desktop app
    Gui(GuiArgs),
    /// Shell completion script for bash, zsh, fish, powershell or elvish
    Completions(CompletionsArgs),
    /// Check what ryte can use here (colors, clipboard, git, desktop app)
    Doctor,
    /// List the color themes
    Themes,
    /// List the languages with syntax highlighting
    Languages,
    /// List the terminal IDE commands
    Commands,
    /// List the key bindings
    Keys,
}

#[derive(Subcommand, Debug)]
pub enum SettingsCmd {
    /// Print a setting's value
    Get {
        key: String,
        /// Print as JSON
        #[arg(long)]
        json: bool,
        /// Print the default instead of your value
        #[arg(long)]
        default: bool,
    },
    /// Change a setting: `ryte settings set editor.tabSize 2`
    Set {
        key: String,
        value: String,
        /// The value is JSON (objects, arrays)
        #[arg(long)]
        json: bool,
    },
    /// Go back to the default for a setting
    Unset { key: String },
    /// List settings
    List {
        /// Only the ones you changed
        #[arg(short, long)]
        modified: bool,
        /// Only one category (part of its name)
        #[arg(short, long)]
        category: Option<String>,
        /// As JSON
        #[arg(long)]
        json: bool,
        /// Only the keys
        #[arg(long)]
        keys: bool,
    },
    /// Find settings by name, key or description
    Search {
        text: String,
        #[arg(long)]
        json: bool,
    },
    /// Everything about one setting
    Describe { key: String },
    /// The categories
    Categories,
    /// Remove all your settings
    Reset {
        /// Do not ask
        #[arg(short, long)]
        yes: bool,
    },
    /// Where settings.json is
    Path,
    /// Open settings.json in the terminal IDE
    Edit,
    /// Check settings.json for unknown keys and wrong types
    Validate,
    /// Copy your settings to a file
    Export { file: PathBuf },
    /// Load settings from a file
    Import {
        file: PathBuf,
        /// Keep settings the file does not mention
        #[arg(long)]
        merge: bool,
    },
}

#[derive(Args, Debug)]
pub struct HexArgs {
    pub file: PathBuf,
    /// Start here (decimal or 0x hex)
    #[arg(short = 's', long, value_name = "OFFSET")]
    pub offset: Option<String>,
    /// Show this many bytes
    #[arg(short = 'n', long, value_name = "BYTES")]
    pub length: Option<String>,
    /// Bytes per line
    #[arg(short = 'w', long, default_value_t = 16)]
    pub width: usize,
    /// Bytes per group
    #[arg(long, default_value_t = 1)]
    pub group: usize,
    /// Leave out the text column
    #[arg(long)]
    pub no_ascii: bool,
    /// Uppercase hex digits
    #[arg(short = 'u', long)]
    pub upper: bool,
    /// Show repeated lines once, with a *
    #[arg(long)]
    pub squeeze: bool,
    /// Output as a C array
    #[arg(long, conflicts_with = "plain")]
    pub c_array: bool,
    /// Only hex digits, no offsets or text
    #[arg(short = 'p', long)]
    pub plain: bool,
}

#[derive(Args, Debug)]
pub struct InspectArgs {
    pub file: PathBuf,
    /// Only the sections
    #[arg(long)]
    pub sections: bool,
    /// Only the symbols
    #[arg(long)]
    pub symbols: bool,
    /// Only the imports
    #[arg(long)]
    pub imports: bool,
    /// Only the exports
    #[arg(long)]
    pub exports: bool,
    /// Only the linked libraries
    #[arg(long)]
    pub libraries: bool,
    /// As JSON
    #[arg(long)]
    pub json: bool,
    /// At most this many rows per list
    #[arg(long, default_value_t = 200)]
    pub limit: usize,
}

#[derive(Args, Debug)]
pub struct StringsArgs {
    pub file: PathBuf,
    /// Shortest string to report
    #[arg(short = 'n', long, default_value_t = 5)]
    pub min: usize,
    /// ascii, utf16 or both
    #[arg(short = 'e', long, default_value = "both")]
    pub encoding: String,
    /// Print the offset of each string
    #[arg(short = 't', long)]
    pub offsets: bool,
    /// Stop after this many
    #[arg(long)]
    pub limit: Option<usize>,
    /// Only strings containing this text
    #[arg(long)]
    pub grep: Option<String>,
}

#[derive(Args, Debug)]
pub struct EntropyArgs {
    pub file: PathBuf,
    /// Also per block of this many bytes
    #[arg(short = 'b', long)]
    pub block: Option<usize>,
    /// Draw a bar per block
    #[arg(long)]
    pub graph: bool,
}

#[derive(Args, Debug)]
pub struct HashArgs {
    pub files: Vec<PathBuf>,
    /// md5, sha1, sha256 or sha512
    #[arg(short = 'a', long, default_value = "sha256")]
    pub algo: String,
    /// All four
    #[arg(long)]
    pub all: bool,
    /// Check against a list written by this command (or sha256sum)
    #[arg(short = 'c', long, value_name = "LIST")]
    pub check: Option<PathBuf>,
    /// Hash this text instead of files
    #[arg(long)]
    pub text: Option<String>,
}

#[derive(Args, Debug)]
pub struct CodecArgs {
    /// Text to convert; without it, standard input or --file
    pub text: Option<String>,
    /// Decode instead of encode
    #[arg(short = 'd', long)]
    pub decode: bool,
    /// Read from this file
    #[arg(short = 'f', long)]
    pub file: Option<PathBuf>,
    /// Write to this file
    #[arg(short = 'o', long)]
    pub output: Option<PathBuf>,
    /// Base64: URL-safe alphabet; URL: encode a path component (keeps /)
    #[arg(long)]
    pub url_safe: bool,
    /// Base64: wrap lines at this width
    #[arg(long)]
    pub wrap: Option<usize>,
}

#[derive(Args, Debug)]
pub struct EscapeArgs {
    /// json, regex, shell, c or unescape-json
    pub mode: String,
    pub text: Option<String>,
}

#[derive(Args, Debug)]
pub struct JsonArgs {
    /// File (or standard input)
    pub file: Option<PathBuf>,
    /// Single line
    #[arg(short = 'm', long)]
    pub minify: bool,
    /// Spaces per level
    #[arg(long, default_value_t = 2)]
    pub indent: usize,
    /// Indent with tabs
    #[arg(long)]
    pub tabs: bool,
    /// Sort object keys
    #[arg(short = 's', long)]
    pub sort_keys: bool,
    /// Print the value at a path: $.items[0].name or items.0.name
    #[arg(short = 'q', long)]
    pub query: Option<String>,
    /// Only check it is valid
    #[arg(long)]
    pub validate: bool,
    /// List the keys of the top object (or of --query)
    #[arg(short = 'k', long)]
    pub keys: bool,
    /// Strings without quotes
    #[arg(short = 'r', long)]
    pub raw: bool,
    /// Every path in the document
    #[arg(long)]
    pub paths: bool,
    /// Rewrite the file
    #[arg(short = 'i', long)]
    pub in_place: bool,
    /// Allow comments and trailing commas
    #[arg(long)]
    pub jsonc: bool,
}

#[derive(Args, Debug)]
pub struct CsvArgs {
    pub file: Option<PathBuf>,
    /// Field separator (default: guess from the file)
    #[arg(short = 'd', long)]
    pub delimiter: Option<char>,
    /// The first row is data, not a header
    #[arg(long)]
    pub no_header: bool,
    /// Only these columns (names or 1-based numbers, comma-separated)
    #[arg(short = 'c', long)]
    pub select: Option<String>,
    /// Sort by this column
    #[arg(long)]
    pub sort: Option<String>,
    /// Sort descending
    #[arg(long)]
    pub desc: bool,
    /// Keep rows where column=value (or column~text to contain)
    #[arg(short = 'f', long)]
    pub filter: Vec<String>,
    /// At most this many rows
    #[arg(short = 'n', long)]
    pub limit: Option<usize>,
    /// Count, sum, min, max and average of each column
    #[arg(long)]
    pub stats: bool,
    /// Output as JSON
    #[arg(long)]
    pub json: bool,
    /// Output as CSV (after filtering)
    #[arg(long)]
    pub csv: bool,
    /// Only the column names
    #[arg(long)]
    pub columns: bool,
}

#[derive(Args, Debug)]
pub struct SearchArgs {
    pub pattern: String,
    /// Files or folders (default: current folder)
    pub paths: Vec<PathBuf>,
    /// The pattern is a regular expression
    #[arg(short = 'e', long)]
    pub regex: bool,
    /// Ignore case
    #[arg(short = 'i', long)]
    pub ignore_case: bool,
    /// Whole words only
    #[arg(short = 'w', long)]
    pub word: bool,
    /// Only files matching this glob (repeatable)
    #[arg(short = 'g', long)]
    pub glob: Vec<String>,
    /// Skip files matching this glob (repeatable)
    #[arg(short = 'x', long)]
    pub exclude: Vec<String>,
    /// Include hidden files
    #[arg(long)]
    pub hidden: bool,
    /// Ignore .gitignore
    #[arg(long)]
    pub no_ignore: bool,
    /// Lines of context around matches
    #[arg(short = 'C', long, default_value_t = 0)]
    pub context: usize,
    /// Count matches per file
    #[arg(short = 'c', long)]
    pub count: bool,
    /// Only the names of matching files
    #[arg(short = 'l', long)]
    pub files_with_matches: bool,
    /// Stop after this many matches per file
    #[arg(short = 'm', long)]
    pub max_count: Option<usize>,
    /// As JSON lines
    #[arg(long)]
    pub json: bool,
    /// Replace matches with this ($1 for groups with --regex)
    #[arg(long)]
    pub replace: Option<String>,
    /// With --replace: show what would change without writing
    #[arg(long)]
    pub dry_run: bool,
}

#[derive(Args, Debug)]
pub struct TreeArgs {
    pub path: Option<PathBuf>,
    /// How deep to go
    #[arg(short = 'L', long)]
    pub depth: Option<usize>,
    /// Include hidden files
    #[arg(short = 'a', long)]
    pub all: bool,
    /// Folders only
    #[arg(short = 'd', long)]
    pub dirs_only: bool,
    /// Show sizes
    #[arg(short = 's', long)]
    pub size: bool,
    /// Ignore .gitignore
    #[arg(long)]
    pub no_ignore: bool,
    /// As JSON
    #[arg(long)]
    pub json: bool,
}

#[derive(Args, Debug)]
pub struct StatArgs {
    pub files: Vec<PathBuf>,
    #[arg(long)]
    pub json: bool,
}

#[derive(Args, Debug)]
pub struct WcArgs {
    pub files: Vec<PathBuf>,
    #[arg(short = 'l', long)]
    pub lines: bool,
    #[arg(short = 'w', long)]
    pub words: bool,
    #[arg(short = 'm', long)]
    pub chars: bool,
    #[arg(short = 'c', long)]
    pub bytes: bool,
}

#[derive(Args, Debug)]
pub struct LinesArgs {
    pub file: Option<PathBuf>,
    #[arg(short = 's', long)]
    pub sort: bool,
    #[arg(short = 'u', long)]
    pub unique: bool,
    #[arg(short = 'r', long)]
    pub reverse: bool,
    /// Sort numbers by value
    #[arg(short = 'n', long)]
    pub numeric: bool,
    #[arg(short = 'i', long)]
    pub ignore_case: bool,
    /// Trim each line
    #[arg(short = 't', long)]
    pub trim: bool,
    /// Drop empty lines
    #[arg(short = 'e', long)]
    pub remove_empty: bool,
    /// Number the lines
    #[arg(long)]
    pub number: bool,
    /// Rewrite the file
    #[arg(long)]
    pub in_place: bool,
}

#[derive(Args, Debug)]
pub struct CaseArgs {
    #[arg(value_enum)]
    pub style: CaseStyle,
    pub text: Option<String>,
}

#[derive(ValueEnum, Clone, Copy, Debug)]
pub enum CaseStyle {
    Upper,
    Lower,
    Title,
    Snake,
    Kebab,
    Camel,
    Pascal,
    Constant,
    Swap,
}

#[derive(Args, Debug)]
pub struct EolArgs {
    pub files: Vec<PathBuf>,
    /// lf or crlf
    #[arg(long)]
    pub to: Option<String>,
}

#[derive(Args, Debug)]
pub struct TrimArgs {
    pub files: Vec<PathBuf>,
    /// Also make sure the file ends with one newline
    #[arg(long)]
    pub final_newline: bool,
    /// Only report, do not change
    #[arg(long)]
    pub check: bool,
}

#[derive(Args, Debug)]
pub struct IndentArgs {
    pub file: PathBuf,
    /// Indent with this many spaces
    #[arg(long, conflicts_with = "tabs")]
    pub spaces: Option<usize>,
    /// Indent with tabs
    #[arg(long)]
    pub tabs: bool,
    /// Width of a tab in the file now
    #[arg(long, default_value_t = 4)]
    pub tab_width: usize,
    /// Rewrite the file
    #[arg(long)]
    pub in_place: bool,
}

#[derive(Args, Debug)]
pub struct NumArgs {
    /// 255, 0xff, 0b1010, 0o17 or 'A'
    pub value: String,
    /// Only this base: dec, hex, bin, oct
    #[arg(long)]
    pub to: Option<String>,
}

#[derive(Args, Debug)]
pub struct CalcArgs {
    /// 2*(3+4), sqrt(2), 2^10, pi, 0xff + 1
    #[arg(num_args = 1.., trailing_var_arg = true)]
    pub expr: Vec<String>,
}

#[derive(Args, Debug)]
pub struct ColorArgs {
    /// #ff8800, rgb(255,136,0) or hsl(32,100%,50%)
    #[arg(num_args = 1.., trailing_var_arg = true)]
    pub value: Vec<String>,
}

#[derive(Args, Debug)]
pub struct UuidArgs {
    #[arg(short = 'n', long, default_value_t = 1)]
    pub count: usize,
    #[arg(short = 'u', long)]
    pub upper: bool,
    #[arg(long)]
    pub no_hyphens: bool,
}

#[derive(Args, Debug)]
pub struct RandomArgs {
    /// Random bytes as hex
    #[arg(long, value_name = "N")]
    pub bytes: Option<usize>,
    /// Random bytes as Base64
    #[arg(long, value_name = "N")]
    pub base64: Option<usize>,
    /// A password of this length
    #[arg(short = 'p', long, value_name = "LENGTH")]
    pub password: Option<usize>,
    /// Passwords without symbols
    #[arg(long)]
    pub no_symbols: bool,
    /// A number from 1 to N
    #[arg(long, value_name = "N")]
    pub number: Option<u64>,
}

#[derive(Args, Debug)]
pub struct TimeArgs {
    /// Unix seconds or milliseconds, or an ISO date; empty for now
    pub value: Option<String>,
    /// Show UTC only
    #[arg(long)]
    pub utc: bool,
    /// Print only: unix, ms or iso
    #[arg(long)]
    pub format: Option<String>,
}

#[derive(Args, Debug)]
pub struct JwtArgs {
    pub token: String,
}

#[derive(Args, Debug)]
pub struct LoremArgs {
    #[arg(short = 'w', long)]
    pub words: Option<usize>,
    #[arg(short = 'p', long)]
    pub paragraphs: Option<usize>,
    #[arg(short = 's', long)]
    pub sentences: Option<usize>,
}

#[derive(Args, Debug)]
pub struct DiffArgs {
    pub left: PathBuf,
    pub right: PathBuf,
    /// Lines of context
    #[arg(short = 'U', long, default_value_t = 3)]
    pub unified: usize,
    /// Side by side
    #[arg(short = 'y', long)]
    pub side_by_side: bool,
    /// Only how many lines changed
    #[arg(long)]
    pub stat: bool,
    /// Ignore whitespace changes
    #[arg(short = 'b', long)]
    pub ignore_whitespace: bool,
    /// Open the comparison in the terminal IDE
    #[arg(long)]
    pub open: bool,
}

#[derive(Subcommand, Debug)]
pub enum GitCmd {
    /// Changed files
    Status {
        #[arg(long)]
        json: bool,
    },
    /// Recent commits
    Log {
        #[arg(short = 'n', long, default_value_t = 20)]
        count: usize,
        /// Draw the branch graph
        #[arg(long)]
        graph: bool,
        /// Only commits touching this path
        path: Option<PathBuf>,
    },
    /// Changes not yet committed
    Diff {
        /// Staged changes
        #[arg(long)]
        staged: bool,
        path: Option<PathBuf>,
    },
    /// Branches, newest first
    Branches,
    /// Who changed each line
    Blame { file: PathBuf },
    /// One commit
    Show { rev: String },
}

#[derive(Args, Debug)]
pub struct ImageArgs {
    pub file: PathBuf,
    /// Width in columns
    #[arg(short = 'W', long)]
    pub width: Option<u16>,
    /// Height in rows
    #[arg(short = 'H', long)]
    pub height: Option<u16>,
    /// Describe the image instead of drawing it
    #[arg(long)]
    pub describe: bool,
    /// Draw with plain characters, no colors
    #[arg(long)]
    pub ascii: bool,
}

#[derive(Args, Debug)]
pub struct RunArgs {
    /// File to run (default: the project)
    pub file: Option<PathBuf>,
    /// Print the command instead of running it
    #[arg(long)]
    pub dry_run: bool,
    /// Arguments for the program
    #[arg(last = true)]
    pub args: Vec<String>,
}

#[derive(Args, Debug)]
pub struct TasksArgs {
    /// Run this task
    pub name: Option<String>,
    #[arg(long)]
    pub json: bool,
}

#[derive(Args, Debug)]
pub struct NewArgs {
    pub file: PathBuf,
    /// Do not open it afterwards
    #[arg(long)]
    pub no_open: bool,
    /// Overwrite if it exists
    #[arg(long)]
    pub force: bool,
}

#[derive(Args, Debug)]
pub struct OpenArgs {
    pub paths: Vec<String>,
}

#[derive(Args, Debug)]
pub struct GuiArgs {
    /// Files or folders for the desktop app
    pub paths: Vec<String>,
    #[arg(long)]
    pub new_window: bool,
    #[arg(short = 'w', long)]
    pub wait: bool,
}

#[derive(Args, Debug)]
pub struct CompletionsArgs {
    #[arg(value_enum)]
    pub shell: clap_complete::Shell,
}
