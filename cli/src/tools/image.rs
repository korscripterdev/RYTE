//! Images as text: two pixels per character cell with the upper half block (▀), or plain
//! characters by brightness. When even that is no use, a written description.

use crate::cli::ImageArgs;
use anyhow::{Context, Result};
use image::{DynamicImage, GenericImageView};
use std::path::Path;

pub type Rgb = (u8, u8, u8);

/// Rows of cells, each the color of its upper and lower pixel.
pub fn half_blocks(img: &DynamicImage, cols: u16, rows: u16, background: Rgb) -> Vec<Vec<(Rgb, Rgb)>> {
    let (w, h) = img.dimensions();
    if w == 0 || h == 0 || cols == 0 || rows == 0 {
        return Vec::new();
    }
    // Fit inside cols × (rows*2) pixels, keeping the aspect ratio (a cell is twice as tall as wide).
    let scale = (cols as f64 / w as f64).min(rows as f64 * 2.0 / h as f64);
    let tw = ((w as f64 * scale).round() as u32).clamp(1, cols as u32);
    let th = ((h as f64 * scale).round() as u32).clamp(2, rows as u32 * 2);
    let small = img.resize_exact(tw, th + th % 2, image::imageops::FilterType::Triangle).to_rgba8();
    let blend = |p: &image::Rgba<u8>| -> Rgb {
        let a = p[3] as u32;
        let mix = |c: u8, b: u8| ((c as u32 * a + b as u32 * (255 - a)) / 255) as u8;
        (mix(p[0], background.0), mix(p[1], background.1), mix(p[2], background.2))
    };
    (0..small.height() / 2)
        .map(|y| (0..small.width()).map(|x| (blend(small.get_pixel(x, y * 2)), blend(small.get_pixel(x, y * 2 + 1)))).collect())
        .collect()
}

pub fn ascii_art(img: &DynamicImage, cols: u16, rows: u16) -> Vec<String> {
    const RAMP: &[u8] = b" .:-=+*#%@";
    let (w, h) = img.dimensions();
    let scale = (cols as f64 / w as f64).min(rows as f64 * 2.0 / h as f64);
    let tw = ((w as f64 * scale) as u32).max(1);
    let th = ((h as f64 * scale / 2.0) as u32).max(1);
    let g = img.resize_exact(tw, th, image::imageops::FilterType::Triangle).to_luma_alpha8();
    (0..th)
        .map(|y| {
            (0..tw)
                .map(|x| {
                    let p = g.get_pixel(x, y);
                    let v = p[0] as usize * p[1] as usize / 255;
                    RAMP[v * (RAMP.len() - 1) / 255] as char
                })
                .collect()
        })
        .collect()
}

/// What a person would say about the picture: size, colors, transparency, brightness.
pub fn describe(path: &Path, img: &DynamicImage) -> Vec<String> {
    let (w, h) = img.dimensions();
    let rgba = img.to_rgba8();
    let n = (w as u64 * h as u64).max(1);
    let (mut r, mut g, mut b, mut transparent) = (0u64, 0u64, 0u64, 0u64);
    let mut buckets: std::collections::HashMap<(u8, u8, u8), u64> = std::collections::HashMap::new();
    for p in rgba.pixels() {
        r += p[0] as u64;
        g += p[1] as u64;
        b += p[2] as u64;
        if p[3] < 250 {
            transparent += 1;
        }
        if p[3] > 0 {
            *buckets.entry((p[0] & 0xe0, p[1] & 0xe0, p[2] & 0xe0)).or_default() += 1;
        }
    }
    let avg = ((r / n) as u8, (g / n) as u8, (b / n) as u8);
    let brightness = (0.299 * avg.0 as f64 + 0.587 * avg.1 as f64 + 0.114 * avg.2 as f64) / 255.0;
    let mut top: Vec<_> = buckets.into_iter().collect();
    top.sort_by(|a, b| b.1.cmp(&a.1));
    let gcd = |mut a: u32, mut b: u32| {
        while b != 0 {
            (a, b) = (b, a % b);
        }
        a.max(1)
    };
    let d = gcd(w, h);
    let mut lines = vec![
        format!("{}", path.file_name().map(|f| f.to_string_lossy().into_owned()).unwrap_or_default()),
        format!("{} × {} pixels (aspect {}:{}), {}", w, h, w / d, h / d, orientation(w, h)),
        format!("format {}, {}", image::ImageFormat::from_path(path).map(|f| format!("{f:?}")).unwrap_or_else(|_| "unknown".into()), color_type(img)),
        format!("average color #{:02x}{:02x}{:02x} ({}), {}", avg.0, avg.1, avg.2, color_name(avg), if brightness > 0.7 { "bright" } else if brightness < 0.3 { "dark" } else { "medium brightness" }),
    ];
    if transparent > 0 {
        lines.push(format!("{:.0}% of the pixels are transparent or see-through", transparent as f64 * 100.0 / n as f64));
    }
    let main: Vec<String> = top.iter().take(5).map(|((r, g, b), c)| format!("{} {:.0}%", color_name((*r + 16, *g + 16, *b + 16)), *c as f64 * 100.0 / n as f64)).collect();
    lines.push(format!("main colors: {}", main.join(", ")));
    if let Ok(m) = std::fs::metadata(path) {
        lines.push(format!("file size {}", super::files::human_size(m.len())));
    }
    lines
}

fn orientation(w: u32, h: u32) -> &'static str {
    if w == h {
        "square"
    } else if w > h {
        "landscape"
    } else {
        "portrait"
    }
}

fn color_type(img: &DynamicImage) -> String {
    format!("{:?}", img.color()).to_lowercase()
}

pub fn color_name((r, g, b): Rgb) -> &'static str {
    let (h, s, l) = super::misc::rgb_to_hsl(r, g, b);
    if l < 0.12 {
        return "black";
    }
    if l > 0.92 {
        return "white";
    }
    if s < 0.15 {
        return if l < 0.4 { "dark gray" } else if l > 0.7 { "light gray" } else { "gray" };
    }
    match h as u32 {
        0..=14 | 346..=360 => "red",
        15..=40 => if l < 0.4 { "brown" } else { "orange" },
        41..=65 => "yellow",
        66..=160 => "green",
        161..=195 => "cyan",
        196..=250 => "blue",
        251..=290 => "purple",
        _ => "pink",
    }
}

pub fn open(path: &Path) -> Result<DynamicImage> {
    image::ImageReader::open(path)?.with_guessed_format()?.decode().with_context(|| format!("{} is not an image this can read", path.display()))
}

pub fn image(a: &ImageArgs) -> Result<()> {
    let img = open(&a.file)?;
    let (tw, th) = crossterm::terminal::size().unwrap_or((80, 24));
    let cols = a.width.unwrap_or(tw.min(120));
    let rows = a.height.unwrap_or(th.saturating_sub(4).max(8));
    if a.describe {
        describe(&a.file, &img).iter().for_each(|l| println!("{l}"));
        return Ok(());
    }
    if a.ascii || !crate::color_enabled() {
        ascii_art(&img, cols, rows).iter().for_each(|l| println!("{l}"));
        return Ok(());
    }
    let truecolor = crate::theme::supports_truecolor();
    let code = |(r, g, b): Rgb, fg: bool| {
        if truecolor {
            format!("{};2;{r};{g};{b}", if fg { 38 } else { 48 })
        } else {
            format!("{};5;{}", if fg { 38 } else { 48 }, crate::theme::to_256(r, g, b))
        }
    };
    for row in half_blocks(&img, cols, rows, (0, 0, 0)) {
        let mut s = String::new();
        for (top, bottom) in row {
            s.push_str(&format!("\x1b[{};{}m▀", code(top, true), code(bottom, false)));
        }
        println!("{s}\x1b[0m");
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn renders_and_names() {
        let img = DynamicImage::ImageRgb8(image::RgbImage::from_fn(40, 20, |x, _| if x < 20 { image::Rgb([255, 0, 0]) } else { image::Rgb([0, 0, 255]) }));
        let rows = half_blocks(&img, 20, 10, (0, 0, 0));
        assert_eq!(rows.len(), 5);
        assert_eq!(rows[0].len(), 20);
        assert_eq!(color_name(rows[0][0].0), "red");
        assert_eq!(color_name(rows[0][19].0), "blue");
        assert_eq!(ascii_art(&img, 10, 5).len(), 2);
    }
}
