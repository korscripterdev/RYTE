//! Byte-level tools: hex dump, binary inspection, strings, entropy, checksums.

use crate::cli::{EntropyArgs, HashArgs, HexArgs, InspectArgs, StringsArgs};
use anyhow::{bail, Context, Result};
use md5::Md5;
use serde_json::json;
use sha1::Sha1;
use sha2::{Digest, Sha256, Sha512};
use std::io::Write;
use std::path::Path;

pub fn parse_number(text: &str) -> Result<u64> {
    let t = text.trim().replace('_', "");
    let (digits, radix) = if let Some(h) = t.strip_prefix("0x").or_else(|| t.strip_prefix("0X")) {
        (h.to_string(), 16)
    } else if let Some(b) = t.strip_prefix("0b").or_else(|| t.strip_prefix("0B")) {
        (b.to_string(), 2)
    } else if let Some(o) = t.strip_prefix("0o").or_else(|| t.strip_prefix("0O")) {
        (o.to_string(), 8)
    } else {
        (t.clone(), 10)
    };
    u64::from_str_radix(&digits, radix).with_context(|| format!("\"{text}\" is not a number"))
}

pub fn read(path: &Path) -> Result<Vec<u8>> {
    if path.as_os_str() == "-" {
        let mut buf = Vec::new();
        std::io::Read::read_to_end(&mut std::io::stdin(), &mut buf)?;
        return Ok(buf);
    }
    std::fs::read(path).with_context(|| format!("reading {}", path.display()))
}

/// One line of a classic hex dump.
pub fn hex_line(offset: u64, chunk: &[u8], width: usize, group: usize, upper: bool, ascii: bool) -> String {
    let mut s = format!("{offset:08x}  ");
    for i in 0..width {
        match chunk.get(i) {
            Some(b) if upper => s.push_str(&format!("{b:02X}")),
            Some(b) => s.push_str(&format!("{b:02x}")),
            None => s.push_str("  "),
        }
        if group > 0 && (i + 1) % group == 0 {
            s.push(' ');
        }
        if width >= 16 && i == width / 2 - 1 {
            s.push(' ');
        }
    }
    if ascii {
        s.push('|');
        s.extend(chunk.iter().map(|&b| if (0x20..0x7f).contains(&b) { b as char } else { '.' }));
        s.push('|');
    }
    s
}

pub fn hex(a: &HexArgs) -> Result<()> {
    let data = read(&a.file)?;
    let start = a.offset.as_deref().map(parse_number).transpose()?.unwrap_or(0) as usize;
    if start > data.len() {
        bail!("offset {start} is past the end ({} bytes)", data.len());
    }
    let len = a.length.as_deref().map(parse_number).transpose()?.map(|n| n as usize).unwrap_or(data.len() - start);
    let bytes = &data[start..(start + len).min(data.len())];
    let width = a.width.clamp(1, 256);
    let out = std::io::stdout();
    let mut out = out.lock();
    if a.c_array {
        writeln!(out, "unsigned char data[{}] = {{", bytes.len())?;
        for chunk in bytes.chunks(12) {
            let row: Vec<String> = chunk.iter().map(|b| format!("0x{b:02x}")).collect();
            writeln!(out, "    {},", row.join(", "))?;
        }
        writeln!(out, "}};")?;
        return Ok(());
    }
    if a.plain {
        for chunk in bytes.chunks(width.max(30)) {
            let s: String = chunk.iter().map(|b| if a.upper { format!("{b:02X}") } else { format!("{b:02x}") }).collect();
            writeln!(out, "{s}")?;
        }
        return Ok(());
    }
    let mut previous: Option<&[u8]> = None;
    let mut starred = false;
    for (i, chunk) in bytes.chunks(width).enumerate() {
        if a.squeeze && previous == Some(chunk) && chunk.len() == width {
            if !starred {
                writeln!(out, "*")?;
                starred = true;
            }
            continue;
        }
        starred = false;
        previous = Some(chunk);
        writeln!(out, "{}", hex_line((start + i * width) as u64, chunk, width, a.group, a.upper, !a.no_ascii))?;
    }
    if a.squeeze || bytes.len() % width != 0 {
        writeln!(out, "{:08x}", start + bytes.len())?;
    }
    Ok(())
}

pub fn entropy(data: &[u8]) -> f64 {
    if data.is_empty() {
        return 0.0;
    }
    let mut counts = [0usize; 256];
    for &b in data {
        counts[b as usize] += 1;
    }
    let n = data.len() as f64;
    counts.iter().filter(|&&c| c > 0).map(|&c| c as f64 / n).map(|p| -p * p.log2()).sum()
}

pub fn entropy_cmd(a: &EntropyArgs) -> Result<()> {
    let data = read(&a.file)?;
    println!("{:.4} bits per byte ({})", entropy(&data), verdict(entropy(&data)));
    if let Some(block) = a.block.or(if a.graph { Some(4096) } else { None }) {
        let block = block.max(16);
        for (i, chunk) in data.chunks(block).enumerate() {
            let e = entropy(chunk);
            if a.graph {
                let bar = "█".repeat((e * 5.0).round() as usize);
                println!("{:08x}  {e:5.2}  {bar}", i * block);
            } else {
                println!("{:08x}  {e:.4}", i * block);
            }
        }
    }
    Ok(())
}

fn verdict(e: f64) -> &'static str {
    if e > 7.2 {
        "close to random: packed, compressed or encrypted"
    } else if e > 6.0 {
        "dense: machine code or compressed parts"
    } else if e > 3.5 {
        "typical code or text"
    } else {
        "low: text, padding or repeated data"
    }
}

pub struct StringHit {
    pub offset: usize,
    pub text: String,
    pub wide: bool,
}

pub fn find_strings(data: &[u8], min: usize, ascii: bool, utf16: bool, limit: usize) -> Vec<StringHit> {
    let printable = |b: u8| (0x20..0x7f).contains(&b) || b == b'\t';
    let mut out = Vec::new();
    if ascii {
        let mut i = 0;
        while i < data.len() && out.len() < limit {
            let mut j = i;
            while j < data.len() && printable(data[j]) {
                j += 1;
            }
            if j - i >= min {
                out.push(StringHit { offset: i, text: String::from_utf8_lossy(&data[i..j.min(i + 4096)]).into_owned(), wide: false });
            }
            i = j + 1;
        }
    }
    if utf16 {
        let mut i = 0;
        while i + 1 < data.len() && out.len() < limit {
            let mut j = i;
            while j + 1 < data.len() && printable(data[j]) && data[j + 1] == 0 {
                j += 2;
            }
            if (j - i) / 2 >= min {
                let text: String = data[i..j].iter().step_by(2).take(4096).map(|&b| b as char).collect();
                out.push(StringHit { offset: i, text, wide: true });
                i = j;
            } else {
                i += 1;
            }
        }
    }
    out.sort_by_key(|h| h.offset);
    out
}

pub fn strings(a: &StringsArgs) -> Result<()> {
    let data = read(&a.file)?;
    let (ascii, utf16) = match a.encoding.as_str() {
        "ascii" => (true, false),
        "utf16" | "utf-16" | "wide" => (false, true),
        "both" => (true, true),
        other => bail!("--encoding takes ascii, utf16 or both, not {other}"),
    };
    let hits = find_strings(&data, a.min.max(1), ascii, utf16, usize::MAX);
    let mut shown = 0;
    let out = std::io::stdout();
    let mut out = out.lock();
    for h in hits {
        if a.grep.as_ref().is_some_and(|g| !h.text.contains(g.as_str())) {
            continue;
        }
        if a.limit.is_some_and(|l| shown >= l) {
            break;
        }
        shown += 1;
        if a.offsets {
            writeln!(out, "{:8x} {}{}", h.offset, if h.wide { "u " } else { "" }, h.text)?;
        } else {
            writeln!(out, "{}", h.text)?;
        }
    }
    Ok(())
}

pub fn digest(algo: &str, data: &[u8]) -> Result<String> {
    fn hexs(b: &[u8]) -> String {
        b.iter().map(|x| format!("{x:02x}")).collect()
    }
    Ok(match algo.to_ascii_lowercase().replace('-', "").as_str() {
        "md5" => hexs(&Md5::digest(data)),
        "sha1" => hexs(&Sha1::digest(data)),
        "sha256" => hexs(&Sha256::digest(data)),
        "sha512" => hexs(&Sha512::digest(data)),
        other => bail!("unknown algorithm {other}: use md5, sha1, sha256 or sha512"),
    })
}

pub fn hash(a: &HashArgs) -> Result<()> {
    if let Some(list) = &a.check {
        let text = std::fs::read_to_string(list)?;
        let mut failed = 0;
        for line in text.lines().filter(|l| !l.trim().is_empty()) {
            let (sum, name) = line.split_once(char::is_whitespace).context("each line needs a checksum and a file name")?;
            let name = name.trim().trim_start_matches('*');
            let algo = match sum.len() {
                32 => "md5",
                40 => "sha1",
                128 => "sha512",
                _ => "sha256",
            };
            let ok = std::fs::read(name).ok().map(|d| digest(algo, &d)).transpose()?.is_some_and(|d| d.eq_ignore_ascii_case(sum));
            println!("{name}: {}", if ok { "OK" } else { "FAILED" });
            failed += usize::from(!ok);
        }
        if failed > 0 {
            bail!("{failed} file(s) did not match");
        }
        return Ok(());
    }
    let algos: Vec<&str> = if a.all { vec!["md5", "sha1", "sha256", "sha512"] } else { vec![a.algo.as_str()] };
    let inputs: Vec<(String, Vec<u8>)> = if let Some(t) = &a.text {
        vec![("-".into(), t.as_bytes().to_vec())]
    } else if a.files.is_empty() {
        vec![("-".into(), read(Path::new("-"))?)]
    } else {
        a.files.iter().map(|f| Ok((f.display().to_string(), read(f)?))).collect::<Result<_>>()?
    };
    for (name, data) in inputs {
        for algo in &algos {
            if a.all {
                println!("{algo:7} {}  {name}", digest(algo, &data)?);
            } else {
                println!("{}  {name}", digest(algo, &data)?);
            }
        }
    }
    Ok(())
}

// ------------------------------------------------------------------ binaries

pub struct Section {
    pub name: String,
    pub address: u64,
    pub offset: u64,
    pub size: u64,
    pub flags: String,
    pub entropy: f64,
}

pub struct Symbol {
    pub name: String,
    pub address: u64,
    pub library: String,
}

#[derive(Default)]
pub struct BinaryInfo {
    pub format: String,
    pub arch: String,
    pub bits: u32,
    pub kind: String,
    pub entry: u64,
    pub sections: Vec<Section>,
    pub symbols: Vec<Symbol>,
    pub imports: Vec<Symbol>,
    pub exports: Vec<Symbol>,
    pub libraries: Vec<String>,
    pub notes: Vec<String>,
}

fn section_entropy(data: &[u8], offset: u64, size: u64) -> f64 {
    let start = (offset as usize).min(data.len());
    let end = (offset.saturating_add(size) as usize).min(data.len());
    entropy(&data[start..end])
}

pub fn inspect_bytes(data: &[u8]) -> Result<BinaryInfo> {
    use goblin::Object;
    let mut info = BinaryInfo::default();
    match Object::parse(data).context("not an executable or library this can read")? {
        Object::Elf(elf) => {
            info.format = "ELF".into();
            info.bits = if elf.is_64 { 64 } else { 32 };
            info.arch = goblin::elf::header::machine_to_str(elf.header.e_machine).trim_start_matches("EM_").into();
            info.kind = match elf.header.e_type {
                1 => "relocatable object",
                2 => "executable",
                3 => "shared object or PIE executable",
                4 => "core dump",
                _ => "other",
            }
            .into();
            info.entry = elf.entry;
            for sh in &elf.section_headers {
                if sh.sh_type == 0 {
                    continue;
                }
                let nobits = sh.sh_type == goblin::elf::section_header::SHT_NOBITS;
                info.sections.push(Section {
                    name: elf.shdr_strtab.get_at(sh.sh_name).unwrap_or("").into(),
                    address: sh.sh_addr,
                    offset: sh.sh_offset,
                    size: if nobits { 0 } else { sh.sh_size },
                    flags: format!(
                        "r{}{}",
                        if sh.is_writable() { "w" } else { "-" },
                        if sh.is_executable() { "x" } else { "-" }
                    ),
                    entropy: if nobits { 0.0 } else { section_entropy(data, sh.sh_offset, sh.sh_size) },
                });
            }
            for s in elf.syms.iter() {
                if let Some(name) = elf.strtab.get_at(s.st_name).filter(|n| !n.is_empty()) {
                    if s.st_type() != 3 && s.st_type() != 4 && s.st_shndx != 0 {
                        info.symbols.push(Symbol { name: name.into(), address: s.st_value, library: String::new() });
                    }
                }
            }
            for s in elf.dynsyms.iter() {
                if let Some(name) = elf.dynstrtab.get_at(s.st_name).filter(|n| !n.is_empty()) {
                    let sym = Symbol { name: name.into(), address: s.st_value, library: String::new() };
                    if s.st_shndx == 0 {
                        info.imports.push(sym);
                    } else if s.st_bind() != 0 {
                        info.exports.push(sym);
                    }
                }
            }
            info.libraries = elf.libraries.iter().map(|s| s.to_string()).collect();
            if info.symbols.is_empty() {
                info.notes.push("stripped: no static symbol table".into());
            }
        }
        Object::PE(pe) => {
            info.format = "PE".into();
            info.bits = if pe.is_64 { 64 } else { 32 };
            info.arch = match pe.header.coff_header.machine {
                0x14c => "x86",
                0x8664 => "x86-64",
                0xaa64 => "ARM64",
                0x1c0 | 0x1c4 => "ARM",
                _ => "other",
            }
            .into();
            info.kind = if pe.is_lib { "DLL" } else { "executable" }.into();
            info.entry = pe.image_base as u64 + pe.entry as u64;
            for s in &pe.sections {
                let c = s.characteristics;
                info.sections.push(Section {
                    name: s.name().unwrap_or("").into(),
                    address: pe.image_base as u64 + s.virtual_address as u64,
                    offset: s.pointer_to_raw_data as u64,
                    size: s.size_of_raw_data as u64,
                    flags: format!(
                        "{}{}{}",
                        if c & 0x4000_0000 != 0 { "r" } else { "-" },
                        if c & 0x8000_0000 != 0 { "w" } else { "-" },
                        if c & 0x2000_0000 != 0 { "x" } else { "-" }
                    ),
                    entropy: section_entropy(data, s.pointer_to_raw_data as u64, s.size_of_raw_data as u64),
                });
            }
            for i in &pe.imports {
                info.imports.push(Symbol { name: i.name.to_string(), address: pe.image_base as u64 + i.rva as u64, library: i.dll.into() });
            }
            for e in &pe.exports {
                info.exports.push(Symbol { name: e.name.unwrap_or("").into(), address: pe.image_base as u64 + e.rva as u64, library: String::new() });
            }
            info.libraries = pe.libraries.iter().map(|s| s.to_string()).collect();
        }
        Object::Mach(mach) => {
            use goblin::mach::Mach;
            let macho = match mach {
                Mach::Binary(m) => m,
                Mach::Fat(fat) => {
                    // Offsets inside a slice are relative to it, so read the chosen slice on its own.
                    let arches: Vec<goblin::mach::fat::FatArch> = fat.iter_arches().filter_map(|a| a.ok()).collect();
                    let mine = if cfg!(target_arch = "aarch64") { 0x0100000c } else { 0x01000007 };
                    let pick = arches.iter().find(|a| a.cputype == mine).or(arches.first()).context("universal file without slices")?;
                    let slice = data.get(pick.offset as usize..(pick.offset as usize).saturating_add(pick.size as usize)).context("slice outside the file")?;
                    let mut inner = inspect_bytes(slice)?;
                    for s in &mut inner.sections {
                        s.offset += pick.offset as u64;
                    }
                    let names: Vec<&str> = arches.iter().map(|a| mach_arch(a.cputype)).collect();
                    inner.notes.insert(0, format!("universal file: {} (showing {})", names.join(", "), mach_arch(pick.cputype)));
                    return Ok(inner);
                }
            };
            info.format = "Mach-O".into();
            info.bits = if macho.is_64 { 64 } else { 32 };
            info.arch = mach_arch(macho.header.cputype).into();
            info.kind = match macho.header.filetype {
                1 => "object",
                2 => "executable",
                6 => "dynamic library",
                8 => "bundle",
                _ => "other",
            }
            .into();
            info.entry = macho.entry;
            for seg in macho.segments.iter() {
                for (sec, _) in seg.sections().unwrap_or_default() {
                    let zerofill = sec.flags & 0xff == 1;
                    info.sections.push(Section {
                        name: format!("{},{}", sec.segname().unwrap_or(""), sec.name().unwrap_or("")),
                        address: sec.addr,
                        offset: sec.offset as u64,
                        size: if zerofill { 0 } else { sec.size },
                        flags: format!(
                            "{}{}{}",
                            if seg.initprot & 1 != 0 { "r" } else { "-" },
                            if seg.initprot & 2 != 0 { "w" } else { "-" },
                            if seg.initprot & 4 != 0 { "x" } else { "-" }
                        ),
                        entropy: if zerofill { 0.0 } else { section_entropy(data, sec.offset as u64, sec.size) },
                    });
                }
            }
            if let Some(syms) = macho.symbols.as_ref() {
                for (name, nlist) in syms.iter().flatten() {
                    if nlist.is_stab() || name.is_empty() {
                        continue;
                    }
                    let sym = Symbol { name: name.into(), address: nlist.n_value, library: String::new() };
                    if nlist.is_undefined() {
                        info.imports.push(sym);
                    } else if nlist.n_type & 1 != 0 {
                        info.exports.push(sym);
                    } else {
                        info.symbols.push(sym);
                    }
                }
            }
            info.libraries = macho.libs.iter().filter(|l| **l != "self").map(|s| s.to_string()).collect();
        }
        Object::Archive(a) => {
            info.format = "ar archive".into();
            info.notes.push(format!("{} members", a.len()));
            info.libraries = a.members().iter().map(|s| s.to_string()).collect();
        }
        _ => bail!("not an executable or library this can read"),
    }
    Ok(info)
}

fn mach_arch(cpu: u32) -> &'static str {
    match cpu {
        7 => "x86",
        0x01000007 => "x86-64",
        12 => "ARM",
        0x0100000c => "ARM64",
        _ => "other",
    }
}

pub fn inspect(a: &InspectArgs) -> Result<()> {
    let data = read(&a.file)?;
    let info = inspect_bytes(&data)?;
    let only = a.sections || a.symbols || a.imports || a.exports || a.libraries;
    let take = |n: usize| n.min(a.limit);
    if a.json {
        let syms = |v: &Vec<Symbol>| -> Vec<serde_json::Value> {
            v.iter().take(a.limit).map(|s| json!({"name": s.name, "address": s.address, "library": s.library})).collect()
        };
        let v = json!({
            "format": info.format, "arch": info.arch, "bits": info.bits, "type": info.kind, "entry": info.entry,
            "sha256": digest("sha256", &data)?,
            "sections": info.sections.iter().map(|s| json!({"name": s.name, "address": s.address, "offset": s.offset,
                "size": s.size, "flags": s.flags, "entropy": (s.entropy * 100.0).round() / 100.0})).collect::<Vec<_>>(),
            "symbols": syms(&info.symbols), "imports": syms(&info.imports), "exports": syms(&info.exports),
            "libraries": info.libraries, "notes": info.notes,
        });
        println!("{}", serde_json::to_string_pretty(&v)?);
        return Ok(());
    }
    if !only {
        println!("{} · {} · {}-bit · {}", info.format, info.arch, info.bits, info.kind);
        if info.entry != 0 {
            println!("entry point  0x{:x}", info.entry);
        }
        println!("size         {} bytes", data.len());
        println!("sha256       {}", digest("sha256", &data)?);
        for n in &info.notes {
            println!("note         {n}");
        }
        println!();
    }
    if !only || a.sections {
        println!("SECTIONS ({})", info.sections.len());
        println!("  {:<28} {:>18} {:>10} {:>10} {:<4} {:>7}", "name", "address", "offset", "size", "flag", "entropy");
        for s in info.sections.iter().take(take(info.sections.len())) {
            let mark = if s.entropy > 7.2 { "  ← packed/encrypted?" } else { "" };
            println!("  {:<28} {:>#18x} {:>#10x} {:>10} {:<4} {:>7.2}{mark}", s.name, s.address, s.offset, s.size, s.flags, s.entropy);
        }
        println!();
    }
    let list = |title: &str, v: &Vec<Symbol>, show: bool| {
        if !show {
            return;
        }
        println!("{title} ({})", v.len());
        for s in v.iter().take(a.limit) {
            if s.library.is_empty() {
                println!("  {:>#18x}  {}", s.address, s.name);
            } else {
                println!("  {:<24} {}", s.library, s.name);
            }
        }
        if v.len() > a.limit {
            println!("  … {} more (--limit)", v.len() - a.limit);
        }
        println!();
    };
    list("SYMBOLS", &info.symbols, !only || a.symbols);
    list("IMPORTS", &info.imports, !only || a.imports);
    list("EXPORTS", &info.exports, !only || a.exports);
    if !only || a.libraries {
        println!("LIBRARIES ({})", info.libraries.len());
        for l in &info.libraries {
            println!("  {l}");
        }
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn numbers_and_hashes() {
        assert_eq!(parse_number("0x10").unwrap(), 16);
        assert_eq!(parse_number("0b101").unwrap(), 5);
        assert_eq!(parse_number("1_000").unwrap(), 1000);
        assert!(parse_number("zz").is_err());
        assert_eq!(digest("sha256", b"abc").unwrap(), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
        assert_eq!(digest("md5", b"").unwrap(), "d41d8cd98f00b204e9800998ecf8427e");
        assert_eq!(entropy(&[7u8; 100]), 0.0);
        assert!((entropy(&(0..=255u8).collect::<Vec<_>>()) - 8.0).abs() < 1e-9);
    }

    #[test]
    fn strings_and_hex() {
        let mut d = b"\x01\x02hello world\x00".to_vec();
        d.extend_from_slice(b"w\0i\0d\0e\0s\0\0\0");
        let hits = find_strings(&d, 5, true, true, 100);
        assert_eq!(hits.len(), 2);
        assert_eq!(hits[0].text, "hello world");
        assert!(hits[1].wide);
        assert!(hex_line(0, b"AB", 4, 1, false, true).contains("41 42"));
    }

    #[test]
    fn inspects_itself() {
        let exe = std::env::current_exe().unwrap();
        let info = inspect_bytes(&std::fs::read(exe).unwrap()).unwrap();
        assert!(!info.sections.is_empty());
        assert!(["ELF", "PE", "Mach-O"].contains(&info.format.as_str()));
    }
}
