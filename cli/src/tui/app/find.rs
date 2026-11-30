//! Find and replace in the open file.

use super::*;

impl App {
    pub fn open_find(&mut self, replace: bool) {
        let selected = self.text().and_then(|t| t.anchor.filter(|a| *a != t.cursor).map(|a| t.doc.borrow().slice(a.min(t.cursor), a.max(t.cursor))));
        if self.text().is_none() {
            return;
        }
        let keep = self.find.take();
        let mut f = keep.unwrap_or(FindBar {
            query: LineInput::default(),
            replace: LineInput::default(),
            replace_on: false,
            on_replace: false,
            case: false,
            regex: false,
            word: false,
            matches: Vec::new(),
            current: 0,
            version: u64::MAX,
            error: None,
        });
        if let Some(s) = selected.filter(|s| !s.contains('\n')) {
            f.query.set(&s);
        }
        f.replace_on = replace || f.replace_on;
        f.on_replace = false;
        f.version = u64::MAX;
        self.find = Some(f);
        self.update_find();
    }

    pub fn update_find(&mut self) {
        let Some(Tab::Text(t)) = self.tab() else { return };
        let doc = t.doc.clone();
        let cursor = t.cursor;
        let Some(f) = self.find.as_mut() else { return };
        let version = doc.borrow().version;
        f.matches.clear();
        f.error = None;
        f.version = version;
        if f.query.text.is_empty() {
            return;
        }
        let re = match tools::files::build_regex(&f.query.text, f.regex, !f.case, f.word) {
            Ok(r) => r,
            Err(e) => {
                f.error = Some(e.to_string());
                return;
            }
        };
        let d = doc.borrow();
        let text = d.rope.to_string();
        for m in re.find_iter(&text).take(100_000) {
            if m.start() == m.end() {
                continue;
            }
            f.matches.push((d.rope.byte_to_char(m.start()), d.rope.byte_to_char(m.end())));
        }
        f.current = f.matches.iter().position(|(a, _)| *a >= cursor).unwrap_or(0);
    }

    pub fn find_step(&mut self, dir: isize) {
        if self.find.is_none() {
            self.open_find(false);
        }
        let Some(f) = self.find.as_mut() else { return };
        if f.matches.is_empty() {
            return;
        }
        let n = f.matches.len() as isize;
        f.current = (f.current as isize + dir).rem_euclid(n) as usize;
        let (a, b) = f.matches[f.current];
        if let Some(t) = self.text() {
            t.anchor = Some(a);
            t.cursor = b;
        }
    }

    pub fn replace_one(&mut self) {
        let Some(f) = self.find.as_ref() else { return };
        let Some(&(a, b)) = f.matches.get(f.current) else { return };
        let (rep, regex, query, case, word) = (f.replace.text.clone(), f.regex, f.query.text.clone(), f.case, f.word);
        if let Some(t) = self.text() {
            let found = t.doc.borrow().slice(a, b);
            let new = if regex {
                tools::files::build_regex(&query, true, !case, word).map(|re| re.replace(&found, rep.as_str()).into_owned()).unwrap_or(rep)
            } else {
                rep
            };
            let c = t.cursor;
            t.doc.borrow_mut().replace(a, b, &new, c, a + new.chars().count());
            t.cursor = a + new.chars().count();
            t.anchor = None;
        }
        self.update_find();
        self.find_step(0);
    }

    pub fn replace_all(&mut self) {
        let Some(f) = self.find.as_ref() else { return };
        let (rep, query) = (f.replace.text.clone(), f.query.text.clone());
        let Ok(re) = tools::files::build_regex(&query, f.regex, !f.case, f.word) else { return };
        let rep = if f.regex { rep } else { rep.replace('$', "$$") };
        let n = f.matches.len();
        if let Some(t) = self.text() {
            let text = t.doc.borrow().rope.to_string();
            let new = re.replace_all(&text, rep.as_str()).into_owned();
            let len = t.doc.borrow().rope.len_chars();
            let c = t.cursor;
            t.doc.borrow_mut().replace(0, len, &new, c, c);
            t.cursor = c.min(t.doc.borrow().rope.len_chars());
            t.anchor = None;
        }
        self.update_find();
        self.say(&trf("Replaced %1 match(es)", &[&n.to_string()]), false);
    }

    // ---------------------------------------------------------------- explorer actions
}
