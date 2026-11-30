//! Small converters: numbers, math, colors, UUIDs, random values, time, JWT.

use crate::cli::*;
use anyhow::{bail, Context, Result};
use base64::Engine;

pub fn num(a: &NumArgs) -> Result<()> {
    let v = a.value.trim();
    let n: i128 = if v.len() == 3 && v.starts_with('\'') && v.ends_with('\'') {
        v.chars().nth(1).unwrap() as i128
    } else if let Some(rest) = v.strip_prefix('-') {
        -(super::bytes::parse_number(rest)? as i128)
    } else {
        super::bytes::parse_number(v)? as i128
    };
    let u = n as u64;
    let lines = [
        ("dec", n.to_string()),
        ("hex", format!("0x{u:x}")),
        ("bin", format!("0b{u:b}")),
        ("oct", format!("0o{u:o}")),
    ];
    match a.to.as_deref() {
        Some(base) => {
            let (_, s) = lines.iter().find(|(k, _)| *k == base).with_context(|| format!("--to takes dec, hex, bin or oct, not {base}"))?;
            println!("{s}");
        }
        None => {
            for (k, s) in &lines {
                println!("{k}  {s}");
            }
            if let Some(c) = char::from_u32(u as u32).filter(|c| !c.is_control() && (0..=0x10ffff).contains(&n)) {
                println!("chr  {c}");
            }
        }
    }
    Ok(())
}

/// Recursive-descent calculator: + - * / % ^, parentheses, functions, pi and e, hex literals.
pub fn calc(expr: &str) -> Result<f64> {
    struct P<'a> {
        s: &'a [u8],
        i: usize,
    }
    impl P<'_> {
        fn ws(&mut self) {
            while self.i < self.s.len() && self.s[self.i].is_ascii_whitespace() {
                self.i += 1;
            }
        }
        fn eat(&mut self, c: u8) -> bool {
            self.ws();
            if self.s.get(self.i) == Some(&c) {
                self.i += 1;
                true
            } else {
                false
            }
        }
        fn expr(&mut self) -> Result<f64> {
            let mut v = self.term()?;
            loop {
                if self.eat(b'+') {
                    v += self.term()?;
                } else if self.eat(b'-') {
                    v -= self.term()?;
                } else {
                    return Ok(v);
                }
            }
        }
        fn term(&mut self) -> Result<f64> {
            let mut v = self.unary()?;
            loop {
                if self.eat(b'*') {
                    v *= self.unary()?;
                } else if self.eat(b'/') {
                    v /= self.unary()?;
                } else if self.eat(b'%') {
                    v %= self.unary()?;
                } else {
                    return Ok(v);
                }
            }
        }
        fn power(&mut self) -> Result<f64> {
            let base = self.atom()?;
            if self.eat(b'^') {
                return Ok(base.powf(self.unary()?)); // right associative; -2^2 is -(2^2)
            }
            Ok(base)
        }
        fn unary(&mut self) -> Result<f64> {
            if self.eat(b'-') {
                return Ok(-self.unary()?);
            }
            if self.eat(b'+') {
                return self.unary();
            }
            self.power()
        }
        fn atom(&mut self) -> Result<f64> {
            self.ws();
            if self.eat(b'(') {
                let v = self.expr()?;
                if !self.eat(b')') {
                    bail!("missing )");
                }
                return Ok(v);
            }
            let start = self.i;
            if self.s[start..].starts_with(b"0x") || self.s[start..].starts_with(b"0b") {
                self.i += 2;
                while self.i < self.s.len() && self.s[self.i].is_ascii_alphanumeric() {
                    self.i += 1;
                }
                let t = std::str::from_utf8(&self.s[start..self.i])?;
                return Ok(super::bytes::parse_number(t)? as f64);
            }
            if self.i < self.s.len() && (self.s[self.i].is_ascii_digit() || self.s[self.i] == b'.') {
                while self.i < self.s.len() && (self.s[self.i].is_ascii_digit() || self.s[self.i] == b'.' || self.s[self.i] == b'_') {
                    self.i += 1;
                }
                if self.i < self.s.len() && (self.s[self.i] == b'e' || self.s[self.i] == b'E') {
                    self.i += 1;
                    if self.i < self.s.len() && (self.s[self.i] == b'-' || self.s[self.i] == b'+') {
                        self.i += 1;
                    }
                    while self.i < self.s.len() && self.s[self.i].is_ascii_digit() {
                        self.i += 1;
                    }
                }
                let t = std::str::from_utf8(&self.s[start..self.i])?.replace('_', "");
                return t.parse::<f64>().with_context(|| format!("bad number {t}"));
            }
            while self.i < self.s.len() && (self.s[self.i].is_ascii_alphanumeric() || self.s[self.i] == b'_') {
                self.i += 1;
            }
            let name = std::str::from_utf8(&self.s[start..self.i])?.to_ascii_lowercase();
            match name.as_str() {
                "pi" => return Ok(std::f64::consts::PI),
                "e" => return Ok(std::f64::consts::E),
                "tau" => return Ok(std::f64::consts::TAU),
                "" => bail!("expected a number at position {}", self.i + 1),
                _ => {}
            }
            if !self.eat(b'(') {
                bail!("unknown name {name}");
            }
            let mut args = vec![self.expr()?];
            while self.eat(b',') {
                args.push(self.expr()?);
            }
            if !self.eat(b')') {
                bail!("missing ) after {name}(");
            }
            let x = args[0];
            Ok(match name.as_str() {
                "sqrt" => x.sqrt(),
                "abs" => x.abs(),
                "sin" => x.sin(),
                "cos" => x.cos(),
                "tan" => x.tan(),
                "asin" => x.asin(),
                "acos" => x.acos(),
                "atan" => x.atan(),
                "ln" => x.ln(),
                "log" | "log10" => x.log10(),
                "log2" => x.log2(),
                "exp" => x.exp(),
                "floor" => x.floor(),
                "ceil" => x.ceil(),
                "round" => x.round(),
                "min" => args.iter().cloned().fold(f64::INFINITY, f64::min),
                "max" => args.iter().cloned().fold(f64::NEG_INFINITY, f64::max),
                "pow" => x.powf(*args.get(1).context("pow needs two numbers")?),
                _ => bail!("unknown function {name}"),
            })
        }
    }
    let mut p = P { s: expr.as_bytes(), i: 0 };
    let v = p.expr()?;
    p.ws();
    if p.i != p.s.len() {
        bail!("unexpected \"{}\" at position {}", &expr[p.i..], p.i + 1);
    }
    Ok(v)
}

pub fn format_number(v: f64) -> String {
    if v.fract() == 0.0 && v.abs() < 1e15 {
        format!("{}", v as i64)
    } else {
        let s = format!("{v:.12}");
        s.trim_end_matches('0').trim_end_matches('.').to_string()
    }
}

pub fn calc_cmd(a: &CalcArgs) -> Result<()> {
    println!("{}", format_number(calc(&a.expr.join(" "))?));
    Ok(())
}

pub fn parse_color(text: &str) -> Result<(u8, u8, u8, f64)> {
    let t = text.trim().to_ascii_lowercase();
    if let Some((r, g, b, a)) = crate::theme::parse_hex(&t) {
        return Ok((r, g, b, a as f64 / 255.0));
    }
    let inner = |prefix: &str| t.strip_prefix(prefix).and_then(|r| r.trim_start_matches('a').strip_prefix('(')).and_then(|r| r.strip_suffix(')'));
    let parts = |s: &str| s.split([',', ' ', '/']).map(str::trim).filter(|p| !p.is_empty()).map(str::to_string).collect::<Vec<_>>();
    let pct = |s: &str, scale: f64| -> Result<f64> {
        Ok(if let Some(p) = s.strip_suffix('%') { p.parse::<f64>()? / 100.0 * scale } else { s.trim_end_matches("deg").parse::<f64>()? })
    };
    if let Some(i) = inner("rgb") {
        let p = parts(i);
        if p.len() < 3 {
            bail!("rgb() needs three numbers");
        }
        let a = p.get(3).map(|x| pct(x, 1.0)).transpose()?.unwrap_or(1.0);
        return Ok((pct(&p[0], 255.0)? as u8, pct(&p[1], 255.0)? as u8, pct(&p[2], 255.0)? as u8, a));
    }
    if let Some(i) = inner("hsl") {
        let p = parts(i);
        if p.len() < 3 {
            bail!("hsl() needs three values");
        }
        let (h, s, l) = (pct(&p[0], 360.0)? / 360.0, pct(&p[1], 1.0)?, pct(&p[2], 1.0)?);
        let a = p.get(3).map(|x| pct(x, 1.0)).transpose()?.unwrap_or(1.0);
        let (r, g, b) = hsl_to_rgb(h, s.min(1.0), l.min(1.0));
        return Ok((r, g, b, a));
    }
    bail!("not a color: use #rrggbb, rgb(r, g, b) or hsl(h, s%, l%)")
}

fn hsl_to_rgb(h: f64, s: f64, l: f64) -> (u8, u8, u8) {
    let q = if l < 0.5 { l * (1.0 + s) } else { l + s - l * s };
    let p = 2.0 * l - q;
    let f = |mut t: f64| {
        t = t.rem_euclid(1.0);
        let v = if t < 1.0 / 6.0 {
            p + (q - p) * 6.0 * t
        } else if t < 0.5 {
            q
        } else if t < 2.0 / 3.0 {
            p + (q - p) * (2.0 / 3.0 - t) * 6.0
        } else {
            p
        };
        (v * 255.0).round() as u8
    };
    (f(h + 1.0 / 3.0), f(h), f(h - 1.0 / 3.0))
}

pub fn rgb_to_hsl(r: u8, g: u8, b: u8) -> (f64, f64, f64) {
    let (r, g, b) = (r as f64 / 255.0, g as f64 / 255.0, b as f64 / 255.0);
    let max = r.max(g).max(b);
    let min = r.min(g).min(b);
    let l = (max + min) / 2.0;
    if max == min {
        return (0.0, 0.0, l);
    }
    let d = max - min;
    let s = if l > 0.5 { d / (2.0 - max - min) } else { d / (max + min) };
    let h = if max == r {
        (g - b) / d + if g < b { 6.0 } else { 0.0 }
    } else if max == g {
        (b - r) / d + 2.0
    } else {
        (r - g) / d + 4.0
    };
    (h * 60.0, s, l)
}

pub fn color(a: &ColorArgs) -> Result<()> {
    let (r, g, b, alpha) = parse_color(&a.value.join(" "))?;
    let (h, s, l) = rgb_to_hsl(r, g, b);
    println!("\x1b[48;2;{r};{g};{b}m      \x1b[0m");
    if alpha < 1.0 {
        println!("hex  #{r:02x}{g:02x}{b:02x}{:02x}", (alpha * 255.0).round() as u8);
        println!("rgb  rgba({r}, {g}, {b}, {alpha:.2})");
    } else {
        println!("hex  #{r:02x}{g:02x}{b:02x}");
        println!("rgb  rgb({r}, {g}, {b})");
    }
    println!("hsl  hsl({:.0}, {:.0}%, {:.0}%)", h, s * 100.0, l * 100.0);
    let lum = |c: u8| {
        let v = c as f64 / 255.0;
        if v <= 0.03928 {
            v / 12.92
        } else {
            ((v + 0.055) / 1.055).powf(2.4)
        }
    };
    let y = 0.2126 * lum(r) + 0.7152 * lum(g) + 0.0722 * lum(b);
    println!("contrast on white {:.2}:1, on black {:.2}:1", 1.05 / (y + 0.05), (y + 0.05) / 0.05);
    Ok(())
}

pub fn random_bytes(n: usize) -> Result<Vec<u8>> {
    let mut buf = vec![0u8; n];
    getrandom::getrandom(&mut buf).map_err(|e| anyhow::anyhow!("no random source: {e}"))?;
    Ok(buf)
}

pub fn uuid_v4() -> Result<String> {
    let mut b = random_bytes(16)?;
    b[6] = (b[6] & 0x0f) | 0x40;
    b[8] = (b[8] & 0x3f) | 0x80;
    let h: String = b.iter().map(|x| format!("{x:02x}")).collect();
    Ok(format!("{}-{}-{}-{}-{}", &h[0..8], &h[8..12], &h[12..16], &h[16..20], &h[20..32]))
}

pub fn uuid(a: &UuidArgs) -> Result<()> {
    for _ in 0..a.count.max(1) {
        let mut u = uuid_v4()?;
        if a.no_hyphens {
            u = u.replace('-', "");
        }
        if a.upper {
            u = u.to_uppercase();
        }
        println!("{u}");
    }
    Ok(())
}

/// Uniform index in 0..n without modulo bias.
fn pick(n: usize) -> Result<usize> {
    let limit = u32::MAX - u32::MAX % n as u32;
    loop {
        let b = random_bytes(4)?;
        let v = u32::from_le_bytes([b[0], b[1], b[2], b[3]]);
        if v < limit {
            return Ok(v as usize % n);
        }
    }
}

pub fn random(a: &RandomArgs) -> Result<()> {
    if let Some(n) = a.bytes {
        println!("{}", random_bytes(n)?.iter().map(|b| format!("{b:02x}")).collect::<String>());
    } else if let Some(n) = a.base64 {
        println!("{}", base64::engine::general_purpose::STANDARD.encode(random_bytes(n)?));
    } else if let Some(n) = a.number {
        if n == 0 {
            bail!("--number needs 1 or more");
        }
        let b = random_bytes(8)?;
        println!("{}", u64::from_le_bytes(b.try_into().unwrap()) % n + 1);
    } else {
        let len = a.password.unwrap_or(20).max(4);
        let mut alphabet: Vec<char> = ('a'..='z').chain('A'..='Z').chain('0'..='9').collect();
        if !a.no_symbols {
            alphabet.extend("!@#$%^&*-_=+?".chars());
        }
        let p: String = (0..len).map(|_| pick(alphabet.len()).map(|i| alphabet[i])).collect::<Result<_>>()?;
        println!("{p}");
    }
    Ok(())
}

/// Days since 1970-01-01 to (year, month, day), proleptic Gregorian.
pub fn civil(days: i64) -> (i64, u32, u32) {
    let z = days + 719468;
    let era = z.div_euclid(146097);
    let doe = z.rem_euclid(146097);
    let yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    let doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    let mp = (5 * doy + 2) / 153;
    let d = (doy - (153 * mp + 2) / 5 + 1) as u32;
    let m = if mp < 10 { mp + 3 } else { mp - 9 } as u32;
    (yoe + era * 400 + i64::from(m <= 2), m, d)
}

pub fn days_from_civil(y: i64, m: u32, d: u32) -> i64 {
    let y = if m <= 2 { y - 1 } else { y };
    let era = y.div_euclid(400);
    let yoe = y.rem_euclid(400);
    let mp = (m as i64 + 9) % 12;
    let doy = (153 * mp + 2) / 5 + d as i64 - 1;
    let doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    era * 146097 + doe - 719468
}

pub fn iso_time(secs: i64, offset_minutes: i64) -> String {
    let t = secs + offset_minutes * 60;
    let (y, m, d) = civil(t.div_euclid(86400));
    let s = t.rem_euclid(86400);
    let zone = if offset_minutes == 0 {
        "Z".to_string()
    } else {
        format!("{}{:02}:{:02}", if offset_minutes < 0 { '-' } else { '+' }, offset_minutes.abs() / 60, offset_minutes.abs() % 60)
    };
    format!("{y:04}-{m:02}-{d:02}T{:02}:{:02}:{:02}{zone}", s / 3600, s % 3600 / 60, s % 60)
}

fn parse_iso(text: &str) -> Option<i64> {
    let t = text.trim();
    let (date, rest) = t.split_at(t.find(['T', ' ']).unwrap_or(t.len()));
    let mut dp = date.split('-');
    let (y, m, d) = (dp.next()?.parse().ok()?, dp.next()?.parse().ok()?, dp.next()?.parse().ok()?);
    let mut secs = days_from_civil(y, m, d) * 86400;
    let rest = rest.trim_start_matches(['T', ' ']);
    if !rest.is_empty() {
        let (clock, zone) = rest.split_at(rest.find(['Z', '+', '-']).unwrap_or(rest.len()));
        let mut cp = clock.split(':');
        secs += cp.next()?.parse::<i64>().ok()? * 3600 + cp.next().unwrap_or("0").parse::<i64>().ok()? * 60;
        secs += cp.next().unwrap_or("0").split('.').next()?.parse::<i64>().ok()?;
        if zone.len() > 1 {
            let sign = if zone.starts_with('-') { -1 } else { 1 };
            let z = zone[1..].replace(':', "");
            let h: i64 = z.get(0..2)?.parse().ok()?;
            let mi: i64 = z.get(2..4).unwrap_or("0").parse().ok()?;
            secs -= sign * (h * 3600 + mi * 60);
        }
    }
    Some(secs)
}

fn local_offset_minutes() -> i64 {
    // The C library knows the local zone; `date +%z` is the portable way to ask without a crate.
    #[cfg(unix)]
    if let Ok(o) = std::process::Command::new("date").arg("+%z").output() {
        let s = String::from_utf8_lossy(&o.stdout).trim().to_string();
        if s.len() == 5 {
            let sign = if s.starts_with('-') { -1 } else { 1 };
            return sign * (s[1..3].parse::<i64>().unwrap_or(0) * 60 + s[3..5].parse::<i64>().unwrap_or(0));
        }
    }
    0
}

pub fn time(a: &TimeArgs) -> Result<()> {
    let now = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH)?;
    let (secs, millis) = match a.value.as_deref().map(str::trim) {
        None | Some("") | Some("now") => (now.as_secs() as i64, now.as_millis() as i64),
        Some(v) if v.chars().all(|c| c.is_ascii_digit() || c == '-') => {
            let n: i64 = v.parse()?;
            if n.abs() > 100_000_000_000 {
                (n.div_euclid(1000), n)
            } else {
                (n, n * 1000)
            }
        }
        Some(v) => {
            let s = parse_iso(v).with_context(|| format!("\"{v}\" is not a Unix time or an ISO date"))?;
            (s, s * 1000)
        }
    };
    match a.format.as_deref() {
        Some("unix") => println!("{secs}"),
        Some("ms") => println!("{millis}"),
        Some("iso") => println!("{}", iso_time(secs, 0)),
        Some(other) => bail!("--format takes unix, ms or iso, not {other}"),
        None => {
            println!("unix   {secs}");
            println!("ms     {millis}");
            println!("utc    {}", iso_time(secs, 0));
            if !a.utc {
                println!("local  {}", iso_time(secs, local_offset_minutes()));
            }
            let diff = now.as_secs() as i64 - secs;
            let (n, unit) = match diff.abs() {
                x if x < 60 => (x, "seconds"),
                x if x < 3600 => (x / 60, "minutes"),
                x if x < 86400 => (x / 3600, "hours"),
                x => (x / 86400, "days"),
            };
            println!("       {}", if diff >= 0 { format!("{n} {unit} ago") } else { format!("in {n} {unit}") });
        }
    }
    Ok(())
}

pub fn jwt(a: &JwtArgs) -> Result<()> {
    let parts: Vec<&str> = a.token.trim().split('.').collect();
    if parts.len() < 2 {
        bail!("a JWT has three parts separated by dots");
    }
    let engine = base64::engine::GeneralPurpose::new(
        &base64::alphabet::URL_SAFE,
        base64::engine::GeneralPurposeConfig::new().with_decode_padding_mode(base64::engine::DecodePaddingMode::Indifferent),
    );
    for (name, part) in [("header", parts[0]), ("payload", parts[1])] {
        let bytes = engine.decode(part).with_context(|| format!("the {name} is not Base64URL"))?;
        let v: serde_json::Value = serde_json::from_slice(&bytes).with_context(|| format!("the {name} is not JSON"))?;
        println!("{name}:\n{}", serde_json::to_string_pretty(&v)?);
        if name == "payload" {
            for key in ["iat", "nbf", "exp"] {
                if let Some(t) = v.get(key).and_then(|x| x.as_i64()) {
                    println!("{key} = {}", iso_time(t, 0));
                }
            }
        }
    }
    println!("signature: not verified");
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn calculator() {
        assert_eq!(calc("2*(3+4)").unwrap(), 14.0);
        assert_eq!(calc("2^3^2").unwrap(), 512.0);
        assert_eq!(calc("-2^2").unwrap(), -4.0);
        assert_eq!(calc("0xff + 1").unwrap(), 256.0);
        assert_eq!(calc("max(1, 5, 3)").unwrap(), 5.0);
        assert!((calc("sqrt(2)").unwrap() - 2f64.sqrt()).abs() < 1e-12);
        assert!(calc("2 +").is_err());
        assert!(calc("foo(1)").is_err());
        assert_eq!(format_number(0.1 + 0.2), "0.3");
    }

    #[test]
    fn colors_and_time() {
        assert_eq!(parse_color("#ff8800").unwrap().0, 255);
        assert_eq!(parse_color("rgb(10, 20, 30)").unwrap(), (10, 20, 30, 1.0));
        let (r, g, b, _) = parse_color("hsl(0, 100%, 50%)").unwrap();
        assert_eq!((r, g, b), (255, 0, 0));
        assert_eq!(iso_time(0, 0), "1970-01-01T00:00:00Z");
        assert_eq!(iso_time(951782400, 0), "2000-02-29T00:00:00Z");
        assert_eq!(parse_iso("2000-02-29T00:00:00Z"), Some(951782400));
        assert_eq!(parse_iso("2000-02-29T09:00:00+09:00"), Some(951782400));
        assert_eq!(civil(days_from_civil(2026, 11, 14)), (2026, 11, 14));
        let u = uuid_v4().unwrap();
        assert_eq!(u.len(), 36);
        assert_eq!(&u[14..15], "4");
    }
}
