//! The launcher without its window, for programs that start it
//! (RecompLauncher, see `recomplauncher.json` at the repository's top):
//!
//! - `--prepare --game <copy>`: what Home > Install the game does for a
//!   player who has nothing yet, or brings an install up to date: the copy
//!   checked (the BCUS98132 disc image, or a folder with PS3_GAME/) and
//!   remembered as the disc, Apple's Command Line Tools, Homebrew's build
//!   tools (the window's Install the build tools), the install's own
//!   checkout of the sources pulled, then the install itself (the sources,
//!   tools/install.sh: setup, stage, decrypt, analyse, lift, spu, build).
//!   When the sources it built last are still the newest, it says "Already
//!   built" and builds nothing (DONE_MARKER). It
//!   prints `progress <0..1> <text>` lines whose fraction never goes back,
//!   the scripts' output as plain lines, and exits with one of the codes in
//!   `Exit`, 0 only when the game's build is there afterwards.
//! - `--play [--game <copy>]` with `RECOMPLAUNCHER=1`: the game started at
//!   once (the same Play as the window's button: the settings, the save
//!   backup, the disc, last.log), no window; the launcher's process becomes
//!   the game's (exec), so its exit code and its lifetime are the game's.
//!   Without RECOMPLAUNCHER=1, `--play` opens the window and presses Play as
//!   before (play_shortcut.rs).
//!
//! Both decide in `run()` before any window or Tauri event loop exists. The
//! install is the window's (install_job, spawn_install, pull_command,
//! brew_install_command in lib.rs); only where its output goes differs
//! (OutputSink).

use crate::*;
use std::collections::VecDeque;
use std::io::Write;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{mpsc, Arc};
use std::time::Instant;

/// The headless prepare's and `--play`'s exit codes (recomplauncher.json's
/// exit_codes says each one to the player, word for word: `says`).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Exit {
    /// Prepare: the game is built. Play: the game was quit normally.
    Ok,
    /// No copy given, not found, not the US disc BCUS98132, not readable, or
    /// the image would not mount.
    Copy,
    /// Something the player has to do first: Apple's Command Line Tools
    /// (their installer is opened), Homebrew, free disk space, or not a Mac.
    NeedsPlayer,
    /// A download failed (the port's sources, the toolkit, Python packages,
    /// the build tools, the decryption keys): the connection.
    Sources,
    /// The install or the build failed (install.log has why).
    Build,
    /// Another prepare, an install in the same checkout, or the game itself
    /// is running.
    Running,
    /// Play: the game is not built yet.
    NotBuilt,
    /// The launcher failed on its own (its settings, starting a program).
    Failed,
}

impl Exit {
    #[cfg(test)]
    pub const ALL: [Exit; 8] = [Exit::Ok, Exit::Copy, Exit::NeedsPlayer, Exit::Sources, Exit::Build, Exit::Running, Exit::NotBuilt, Exit::Failed];

    pub fn code(self) -> i32 {
        match self {
            Exit::Ok => 0,
            Exit::Copy => 40,
            Exit::NeedsPlayer => 41,
            Exit::Sources => 42,
            Exit::Build => 43,
            Exit::Running => 44,
            Exit::NotBuilt => 45,
            Exit::Failed => 46,
        }
    }

    /// What the player is told (recomplauncher.json's exit_codes; "ok" for
    /// a normal end).
    pub fn says(self) -> &'static str {
        match self {
            Exit::Ok => "ok",
            Exit::Copy => "Your copy isn't the one this port reads: it needs your own Heavenly Sword US disc, BCUS98132, as a decrypted disc image (.iso) or a folder with PS3_GAME in it. Other regions don't work yet. Pick it again on the game's page.",
            Exit::NeedsPlayer => "Your Mac needs something first: Apple's Command Line Tools (their installer opened: finish it), Homebrew (brew.sh) for the build tools, or about 6 GB of free disk space. The setup's last lines say which; then set the game up again.",
            Exit::Sources => "Couldn't download what the build needs (the port's sources, the toolkit, its Python packages, the build tools or the decryption keys). Check the internet connection and set the game up again.",
            Exit::Build => "Building the game failed. Set it up again: it continues where it stopped. install.log in the logs folder says why.",
            Exit::Running => "Heavenly Sword is already running, or another setup of it is. Close it or wait for it, then try again.",
            Exit::NotBuilt => "The game isn't built yet. Set it up again on the game's page (the first time takes 30 to 60 minutes).",
            Exit::Failed => "The Heavenly Sword launcher couldn't start it. Open the launcher itself to see why.",
        }
    }
}

// ---------------------------------------------------------------------------
// The command line
// ---------------------------------------------------------------------------

pub const PREPARE_ARG: &str = "--prepare";
pub const GAME_ARG: &str = "--game";

#[derive(Debug, PartialEq)]
pub enum Mode {
    /// `--prepare [--game <copy>]`: the headless install.
    Prepare { game: Option<PathBuf> },
    /// `--play [--game <copy>]` started by RecompLauncher: the game, no window.
    PlayDirect { game: Option<PathBuf> },
    /// The window (with `--play`: Play once it is up).
    Window { game: Option<PathBuf> },
}

/// `--game <path>` or `--game=<path>`.
pub fn game_arg(args: &[String]) -> Option<PathBuf> {
    let mut it = args.iter().skip(1);
    while let Some(a) = it.next() {
        if let Some(v) = a.strip_prefix("--game=") {
            return Some(PathBuf::from(v)).filter(|p| !p.as_os_str().is_empty());
        }
        if a == GAME_ARG {
            return it.next().filter(|v| !v.is_empty()).map(PathBuf::from);
        }
    }
    None
}

/// What the command line (argv, program first) asks for; `recomplauncher`:
/// RECOMPLAUNCHER=1 is set (under_recomplauncher).
pub fn mode(args: &[String], recomplauncher: bool) -> Mode {
    let game = game_arg(args);
    if args.iter().skip(1).any(|a| a == PREPARE_ARG) {
        Mode::Prepare { game }
    } else if recomplauncher && play_shortcut::requested(args.iter().cloned()) {
        Mode::PlayDirect { game }
    } else {
        Mode::Window { game }
    }
}

/// RecompLauncher sets RECOMPLAUNCHER=1 for every game it starts.
pub fn under_recomplauncher() -> bool {
    std::env::var("RECOMPLAUNCHER").is_ok_and(|v| v.trim() == "1")
}

// ---------------------------------------------------------------------------
// The player's copy
// ---------------------------------------------------------------------------

#[derive(Debug, PartialEq)]
pub enum GameCopy {
    /// A folder with PS3_GAME/ (its root).
    Folder(PathBuf),
    /// A disc image (.iso).
    Image(PathBuf),
}

/// A disc ID as written in PS3_DISC.SFB or PARAM.SFO, compared without the
/// dash: "BCUS-98132" and "BCUS98132" are the same.
fn id_key(v: &str) -> String {
    v.chars().filter(|c| c.is_ascii_alphanumeric()).collect::<String>().to_ascii_uppercase()
}

/// The TITLE_ID in a PS3_DISC.SFB: ".SFB", then 0x20-byte entries from 0x20
/// (a 16-byte name, the value's offset and length, big-endian).
pub fn sfb_title_id(d: &[u8]) -> Option<String> {
    if d.len() < 0x40 || &d[..4] != b".SFB" {
        return None;
    }
    let be = |o: usize| u32::from_be_bytes([d[o], d[o + 1], d[o + 2], d[o + 3]]) as usize;
    let mut at = 0x20;
    while at + 0x20 <= d.len().min(0x200) {
        let name = &d[at..at + 16];
        if name.split(|&b| b == 0).next() == Some(b"TITLE_ID") {
            let (off, len) = (be(at + 16), be(at + 20));
            let v = d.get(off..off.checked_add(len)?)?;
            return Some(String::from_utf8_lossy(v.split(|&b| b == 0).next().unwrap_or(&[])).trim().to_string());
        }
        at += 0x20;
    }
    None
}

/// A file or folder in an ISO 9660 directory.
struct IsoEntry {
    name: String,
    lba: u64,
    size: u64,
    dir: bool,
}

fn read_exact_at(f: &mut fs::File, at: u64, len: usize) -> Option<Vec<u8>> {
    let mut buf = vec![0u8; len];
    f.seek(SeekFrom::Start(at)).ok()?;
    f.read_exact(&mut buf).ok()?;
    Some(buf)
}

/// An ISO 9660 image's block size and root directory (its primary volume
/// descriptor, sector 16), when it is one.
fn iso_root(f: &mut fs::File) -> Option<(u64, u64, u64)> {
    let pvd = read_exact_at(f, 16 * 2048, 2048)?;
    if pvd[0] != 1 || &pvd[1..6] != b"CD001" {
        return None;
    }
    let le32 = |o: usize| u32::from_le_bytes([pvd[o], pvd[o + 1], pvd[o + 2], pvd[o + 3]]) as u64;
    let block = u16::from_le_bytes([pvd[128], pvd[129]]) as u64;
    let block = if block == 0 { 2048 } else { block };
    Some((block, le32(156 + 2), le32(156 + 10)))
}

/// The entries of an ISO 9660 directory (at most 1 MiB of it is read).
fn iso_dir(f: &mut fs::File, block: u64, lba: u64, size: u64) -> Vec<IsoEntry> {
    let Some(d) = read_exact_at(f, lba * block, size.min(1 << 20) as usize) else { return Vec::new() };
    let mut out = Vec::new();
    let mut at = 0usize;
    while at + 33 < d.len() {
        let len = d[at] as usize;
        if len == 0 {
            // records never cross a block: the rest of this one is padding
            at = (at / block as usize + 1) * block as usize;
            continue;
        }
        if len < 34 || at + len > d.len() {
            break;
        }
        let r = &d[at..at + len];
        let le32 = |o: usize| u32::from_le_bytes([r[o], r[o + 1], r[o + 2], r[o + 3]]) as u64;
        let name_len = r[32] as usize;
        let raw = &r[33..(33 + name_len).min(len)];
        if raw != [0] && raw != [1] {
            let name = String::from_utf8_lossy(raw);
            let name = name.split(';').next().unwrap_or("").trim_end_matches('.').to_string();
            out.push(IsoEntry { name, lba: le32(2), size: le32(10), dir: r[25] & 2 != 0 });
        }
        at += len;
    }
    out
}

/// What a disc image says about itself, read from its ISO 9660 file system
/// without mounting it: PS3_GAME/PARAM.SFO's TITLE_ID and version, and
/// PS3_DISC.SFB's TITLE_ID when it has one. Errors are the player's.
struct ImageIds {
    sfo_id: String,
    version: String,
    sfb_id: Option<String>,
}

fn image_ids(p: &Path) -> Result<ImageIds, String> {
    let mut f = fs::File::open(p).map_err(|e| format!("Couldn't read {}: {e}", p.display()))?;
    let (block, lba, size) = iso_root(&mut f).ok_or_else(|| format!("{} isn't a disc image (.iso): pick your Heavenly Sword disc image or its folder.", p.display()))?;
    let find = |es: &[IsoEntry], n: &str| es.iter().position(|e| e.name.eq_ignore_ascii_case(n));
    let has_game = |es: &[IsoEntry]| find(es, "PS3_GAME").is_some_and(|i| es[i].dir);
    let mut root = iso_dir(&mut f, block, lba, size);
    if !has_game(&root) {
        // the game in a folder of its own, one level down (disc_root_of): a
        // disc's (with PS3_DISC.SFB) first, then by name
        let mut subs: Vec<(bool, String, Vec<IsoEntry>)> = Vec::new();
        for e in root.iter().filter(|e| e.dir) {
            let es = iso_dir(&mut f, block, e.lba, e.size);
            if has_game(&es) {
                subs.push((find(&es, "PS3_DISC.SFB").is_none(), e.name.clone(), es));
            }
        }
        subs.sort_by(|a, b| (a.0, &a.1).cmp(&(b.0, &b.1)));
        if let Some((_, _, es)) = subs.into_iter().next() {
            root = es;
        }
    }
    let game = find(&root, "PS3_GAME").filter(|&i| root[i].dir).ok_or_else(|| format!("{} isn't a PS3 game disc (it has no PS3_GAME folder).", p.display()))?;
    let sfb_id = find(&root, "PS3_DISC.SFB")
        .filter(|&i| !root[i].dir)
        .and_then(|i| read_exact_at(&mut f, root[i].lba * block, root[i].size.min(64 * 1024) as usize))
        .map(|d| sfb_title_id(&d).unwrap_or_default());
    let entries = iso_dir(&mut f, block, root[game].lba, root[game].size);
    let sfo = entries
        .into_iter()
        .find(|e| e.name.eq_ignore_ascii_case("PARAM.SFO") && !e.dir)
        .and_then(|e| read_exact_at(&mut f, e.lba * block, e.size.min(64 * 1024) as usize))
        .map(|d| saves::sfo_values(&d))
        .filter(|v| !v.is_empty())
        .ok_or_else(|| format!("{}: its PS3_GAME/PARAM.SFO can't be read (is it a decrypted disc image?).", p.display()))?;
    Ok(ImageIds {
        sfo_id: sfo.get("TITLE_ID").cloned().unwrap_or_default(),
        version: sfo.get("VERSION").or(sfo.get("APP_VER")).cloned().unwrap_or_default(),
        sfb_id,
    })
}

fn wrong_disc(id: &str) -> String {
    if id.is_empty() {
        "That disc's ID can't be read: this port needs your Heavenly Sword US disc, BCUS98132.".into()
    } else {
        format!("That disc is {id}, not Heavenly Sword's US disc BCUS98132 (other regions don't work yet).")
    }
}

/// Whether `p` is the player's BCUS98132 disc: a disc image whose
/// PS3_GAME/PARAM.SFO says BCUS98132 (and whose PS3_DISC.SFB, when there,
/// agrees), or a folder with PS3_GAME/ (or PS3_GAME itself) whose PARAM.SFO
/// says so, with the same PS3_DISC.SFB check, and that has the EBOOT. Reads
/// only; returns the copy and its version (may be empty). The error is said
/// to the player.
pub fn check_copy(p: &Path) -> Result<(GameCopy, String), String> {
    if !p.exists() {
        return Err(format!("{} isn't there: pick your Heavenly Sword disc image (.iso) or its folder again.", p.display()));
    }
    if p.is_dir() {
        let root = disc_root_of(p).ok_or_else(|| format!("{} has no PS3_GAME folder: pick the folder that holds PS3_GAME, or the disc image (.iso).", p.display()))?;
        let sfo = saves::read_sfo(&root.join("PS3_GAME/PARAM.SFO")).ok_or("Its PS3_GAME/PARAM.SFO can't be read: the copy may be incomplete.")?;
        let id = sfo.get("TITLE_ID").cloned().unwrap_or_default();
        if id_key(&id) != TITLE_ID {
            return Err(wrong_disc(&id));
        }
        if let Ok(d) = fs::read(root.join("PS3_DISC.SFB")) {
            let sfb = sfb_title_id(&d).unwrap_or_default();
            if id_key(&sfb) != TITLE_ID {
                return Err(wrong_disc(&sfb));
            }
        }
        if !root.join("PS3_GAME/USRDIR/EBOOT.BIN").is_file() {
            return Err("That folder has no PS3_GAME/USRDIR/EBOOT.BIN: the copy is incomplete.".into());
        }
        let version = sfo.get("VERSION").or(sfo.get("APP_VER")).cloned().unwrap_or_default();
        return Ok((GameCopy::Folder(root), version));
    }
    let ids = image_ids(p)?;
    if id_key(&ids.sfo_id) != TITLE_ID {
        return Err(wrong_disc(&ids.sfo_id));
    }
    if let Some(sfb) = ids.sfb_id.filter(|s| id_key(s) != TITLE_ID) {
        return Err(wrong_disc(&sfb));
    }
    Ok((GameCopy::Image(p.to_path_buf()), ids.version))
}

/// `--game` with the window: check it and remember it as the disc before
/// the window opens. Returns whether `--play` may go ahead (no `--game`, or a
/// good one).
pub fn window_game(game: Option<&Path>) -> bool {
    let Some(g) = game else { return true };
    match check_copy(g).and_then(|_| remember_disc(g)) {
        Ok(root) => {
            eprintln!("[launcher] --game: the disc is {}", root.display());
            true
        }
        Err(e) => {
            eprintln!("[launcher] --game {}: {e} (--play is not started)", g.display());
            false
        }
    }
}

// ---------------------------------------------------------------------------
// Progress
// ---------------------------------------------------------------------------

/// One output line, ignoring a closed stdout (the program that started us
/// may have stopped reading).
fn say(line: &str) {
    let mut o = std::io::stdout().lock();
    let _ = writeln!(o, "{line}");
    let _ = o.flush();
}

/// `progress <fraction> <text>` (RecompLauncher's prepare contract): the
/// fraction from 0 to 1 with three decimals, the text on one line.
pub fn progress_line(f: f64, text: &str) -> String {
    let text: String = text.split_whitespace().collect::<Vec<_>>().join(" ");
    format!("progress {:.3} {text}", f.clamp(0.0, 1.0))
}

/// `wrong-input <id> <reason>` (RecompLauncher's prepare contract): the copy
/// the player picked (recomplauncher.json's input "game") is refused, so the
/// setup screen goes back to its row with the reason, on one line.
pub fn wrong_input_line(reason: &str) -> String {
    format!("wrong-input game {}", reason.split_whitespace().collect::<Vec<_>>().join(" "))
}

/// A terminal's colour and bold escapes (\x1b[...m) taken out.
pub fn strip_esc(line: &str) -> String {
    let mut out = String::with_capacity(line.len());
    let mut it = line.chars().peekable();
    while let Some(c) = it.next() {
        if c == '\x1b' && it.peek() == Some(&'[') {
            it.next();
            for c in it.by_ref() {
                if c.is_ascii_alphabetic() {
                    break;
                }
            }
            continue;
        }
        out.push(c);
    }
    out
}

/// A script's output line as it is printed: without escapes, and indented
/// when it would read as a progress line itself.
pub fn log_line(raw: &str) -> String {
    let l = strip_esc(raw);
    if l.starts_with("progress") {
        format!("  {l}")
    } else {
        l
    }
}

/// The progress lines printed: the fraction never goes back, and a line is
/// printed only when the text changes or the fraction moves by half a
/// percent.
#[derive(Default)]
pub struct Reporter {
    last: f64,
    printed: f64,
    text: String,
    any: bool,
}

impl Reporter {
    pub fn update(&mut self, f: f64, text: &str) -> Option<String> {
        let f = f.clamp(0.0, 1.0).max(self.last);
        self.last = f;
        if self.any && text == self.text && f < self.printed + 0.005 && !(f >= 1.0 && self.printed < 1.0) {
            return None;
        }
        self.any = true;
        self.printed = f;
        self.text = text.to_string();
        Some(progress_line(f, text))
    }

    /// The same, always printed (a step's end or a failure's reason).
    pub fn force(&mut self, f: f64, text: &str) -> String {
        self.any = false;
        self.update(f, text).unwrap_or_default()
    }

    fn say(&mut self, f: f64, text: &str) {
        if let Some(l) = self.update(f, text) {
            say(&l);
        }
    }

    fn fail(&mut self, text: &str) {
        let l = self.force(self.last, text);
        say(&l);
    }

    #[cfg(test)]
    pub fn last(&self) -> f64 {
        self.last
    }
}

/// The install's steps, as the window's progress bar has them
/// (src/progress.ts: the same ids and weights, a step's rough share of a full
/// install on an Apple-silicon Mac).
pub const STEP_IDS: [&str; 8] = ["sources", "setup", "stage", "decrypt", "analyse", "lift", "spu", "build"];
const WEIGHT: [f64; 8] = [1.0, 4.0, 1.0, 1.0, 5.0, 20.0, 8.0, 60.0];

/// The bar's shares: before the install (the copy, the Command Line Tools),
/// Homebrew's build tools, the sources' update, then the install itself up
/// to INSTALL_TO ("Ready to play" is 1).
const DEPS_FROM: f64 = 0.03;
const DEPS_TO: f64 = 0.08;
const PULL_AT: f64 = 0.09;
const INSTALL_FROM: f64 = 0.10;
const INSTALL_TO: f64 = 0.99;

/// Where the bar stays while a finished build is only being checked:
/// RecompLauncher takes a second number between 0 and 1 for a build and
/// opens its progress window.
const CHECK_AT: f64 = 0.01;

/// Says which commit the build beside it was made from. Written once an
/// install finished, taken away before the next one starts, so a build cut
/// short never has it (recomplauncher.json's prepare.done names it). It is in
/// the build's folder: without the build there is no marker either.
const DONE_MARKER: &str = "setup.done";

fn done_marker(root: &Path) -> PathBuf {
    root.join(BUILD_DIR).join(DONE_MARKER)
}

/// Whether `root` has a finished build of exactly the commit `head`.
fn built_from(root: &Path, head: &str) -> bool {
    !head.is_empty() && resolve_builds(root).ok && fs::read_to_string(done_marker(root)).is_ok_and(|v| v.trim() == head)
}

/// Whether `root` has a finished build, of any commit.
fn has_finished_build(root: &Path) -> bool {
    resolve_builds(root).ok && done_marker(root).is_file()
}

fn clear_done(root: &Path) -> Result<(), String> {
    let p = done_marker(root);
    match fs::remove_file(&p) {
        Err(e) if e.kind() != std::io::ErrorKind::NotFound => Err(format!("{}: {e}", p.display())),
        _ => Ok(()),
    }
}

fn write_done(root: &Path, head: &str) -> Result<(), String> {
    let p = done_marker(root);
    fs::write(&p, format!("{head}\n")).map_err(|e| format!("{}: {e}", p.display()))
}

/// RecompLauncher can move the game's folder. CMake keeps full paths, and a
/// configured build folder that was moved refuses every build after that, so
/// its configuration goes and tools/rebuild.sh configures again. Every file is
/// compiled again then. A folder only written another way (a link) stays.
fn forget_moved_build(root: &Path) -> Result<(), String> {
    let build = root.join(BUILD_DIR);
    let cache = build.join("CMakeCache.txt");
    let Ok(text) = fs::read(&cache) else { return Ok(()) };
    let text = String::from_utf8_lossy(&text);
    let Some(home) = text.lines().find_map(|l| l.strip_prefix("CMAKE_HOME_DIRECTORY:INTERNAL=")) else { return Ok(()) };
    if same_dir(Path::new(home), &root.join("port")) {
        return Ok(());
    }
    // the cache last: it is what tells a moved build, should this be cut short
    for p in [build.join("build.ninja"), cache] {
        match fs::remove_file(&p) {
            Err(e) if e.kind() != std::io::ErrorKind::NotFound => return Err(format!("{}: {e}", p.display())),
            _ => {}
        }
    }
    Ok(())
}

/// The window's Install and Rebuild on the build RecompLauncher plays (the
/// sources in the data folder it gives): the marker goes before they start
/// and is back once they ended well, with the commit that is built then; a
/// rebuild of some steps only (`full` false) puts back the one it found. A
/// setup started meanwhile is refused (prepare.lock). Any other build only
/// loses a marker it has.
pub(crate) fn keep_marker(root: &Path, full: bool, sink: Arc<dyn OutputSink>) -> Result<Arc<dyn OutputSink>, String> {
    keep_marker_in(given_data().as_deref(), root, full, sink)
}

fn keep_marker_in(given: Option<&Path>, root: &Path, full: bool, sink: Arc<dyn OutputSink>) -> Result<Arc<dyn OutputSink>, String> {
    let Some(data) = given.filter(|d| root == d.join("src") || same_dir(root, &d.join("src"))) else {
        clear_done(root)?;
        return Ok(sink);
    };
    let lock = take_lock(data)?.ok_or(PREPARING)?;
    let before = fs::read_to_string(done_marker(root)).ok().map(|v| v.trim().to_string());
    forget_moved_build(root)?;
    clear_done(root)?;
    Ok(Arc::new(MarkedSink { sink, root: root.to_path_buf(), full, before, lock: Mutex::new(Some(lock)) }))
}

const PREPARING: &str = "another setup of the game is running: wait for it to finish";

/// The window's Get the new sources waits for a setup RecompLauncher runs.
pub(crate) fn refuse_while_preparing() -> Result<(), String> {
    match given_data() {
        Some(d) => take_lock(&d)?.map(drop).ok_or(PREPARING.into()),
        None => Ok(()),
    }
}

/// keep_marker's sink: everything goes on to `sink`, the marker first.
struct MarkedSink {
    sink: Arc<dyn OutputSink>,
    root: PathBuf,
    full: bool,
    before: Option<String>,
    lock: Mutex<Option<fs::File>>,
}

impl OutputSink for MarkedSink {
    fn line(&self, line: &str) {
        self.sink.line(line);
    }
    fn exit(&self, code: i32) {
        let commit = if self.full { Some(update::head(&self.root)) } else { self.before.clone() };
        if let Some(c) = commit.filter(|c| code == 0 && !c.is_empty() && resolve_builds(&self.root).ok) {
            // not written: RecompLauncher sets the game up once more
            let _ = write_done(&self.root, &c);
        }
        self.lock.lock().unwrap().take();
        self.sink.exit(code);
    }
}

/// The whole bar, for the install's own share done.
pub fn install_overall(fraction: f64) -> f64 {
    INSTALL_FROM + (INSTALL_TO - INSTALL_FROM) * fraction.clamp(0.0, 1.0)
}

#[derive(Clone, Copy, Debug, PartialEq)]
enum StepState {
    Pending,
    Running,
    Done,
    Skipped,
    Error,
}

#[derive(Clone, Copy)]
struct Step {
    state: StepState,
    start: f64,
    sub: Option<f64>,
}

/// The install's progress from the scripts' "==> <step>" lines, as
/// src/progress.ts reads them: the next step ends the one before, steps gone
/// past without a line count as skipped, "==> [k/n]" moves the running step
/// along, "==> done" ends the run. Times are in seconds from any start.
pub struct StepTracker {
    steps: Vec<Step>,
}

impl Default for StepTracker {
    fn default() -> Self {
        StepTracker { steps: vec![Step { state: StepState::Pending, start: 0.0, sub: None }; STEP_IDS.len()] }
    }
}

impl StepTracker {
    fn current(&mut self) -> Option<&mut Step> {
        self.steps.iter_mut().find(|s| s.state == StepState::Running)
    }

    fn close(&mut self, state: StepState) {
        if let Some(c) = self.current() {
            c.state = state;
        }
    }

    pub fn feed(&mut self, raw: &str, t: f64) {
        let line = strip_esc(raw);
        // "==>", then at least one space
        let Some(rest) = line.strip_prefix("==>").filter(|r| r.starts_with(char::is_whitespace)) else { return };
        let rest = rest.trim_start();
        if let Some(k) = rest.strip_prefix('[').and_then(|r| r.split_once(']')).and_then(|(kn, _)| kn.split_once('/')) {
            if let (Ok(k), Ok(n)) = (k.0.trim().parse::<f64>(), k.1.trim().parse::<f64>()) {
                if let Some(c) = self.current() {
                    c.sub = Some(((k - 1.0) / n.max(1.0)).clamp(0.0, 1.0));
                }
            }
            return;
        }
        let word: String = rest.chars().take_while(|c| c.is_ascii_lowercase()).collect();
        if word.is_empty() {
            return;
        }
        if word == "done" {
            self.close(StepState::Done);
            return;
        }
        let Some(i) = STEP_IDS.iter().position(|s| *s == word) else { return };
        self.close(StepState::Done);
        for s in &mut self.steps[..i] {
            if s.state == StepState::Pending {
                s.state = StepState::Skipped;
            }
        }
        self.steps[i] = Step { state: StepState::Running, start: t, sub: None };
    }

    /// The run ended: the running step done or failed; on success what never
    /// ran counts as skipped.
    pub fn finish(&mut self, ok: bool) {
        self.close(if ok { StepState::Done } else { StepState::Error });
        if ok {
            for s in &mut self.steps {
                if s.state == StepState::Pending {
                    s.state = StepState::Skipped;
                }
            }
        }
    }

    /// The share of the run done at `t`: a running step counts as far as it
    /// says, or as half done after two minutes and at most 90 %.
    pub fn fraction(&self, t: f64) -> f64 {
        let total: f64 = WEIGHT.iter().sum();
        let mut done = 0.0;
        for (s, w) in self.steps.iter().zip(WEIGHT) {
            match s.state {
                StepState::Done | StepState::Skipped => done += w,
                StepState::Running => {
                    let el = (t - s.start).max(0.0);
                    done += w * s.sub.unwrap_or(0.0).max((el / (el + 120.0)).min(0.9));
                }
                _ => {}
            }
        }
        done / total
    }

    /// The step running, or the one that failed.
    pub fn stage(&self) -> Option<&'static str> {
        self.steps.iter().position(|s| matches!(s.state, StepState::Running | StepState::Error)).map(|i| STEP_IDS[i])
    }
}

/// A step's text under the progress bar.
pub fn stage_text(id: Option<&str>) -> &'static str {
    match id {
        Some("sources") => "Downloading the port's sources",
        Some("setup") => "Setting up the toolkit, Python and the decryption keys",
        Some("stage") => "Copying EBOOT.BIN from your disc",
        Some("decrypt") => "Decrypting EBOOT.BIN",
        Some("analyse") => "Analysing the game's code",
        Some("lift") => "Translating the game's code",
        Some("spu") => "Translating the SPU programs",
        Some("build") => "Compiling the game (the longest step)",
        _ => "Starting the build",
    }
}

/// What a running child's output moves: the install's steps, or a bar that
/// only creeps forward with time between two points (the build tools, the
/// sources' pull).
enum Bar {
    Install(StepTracker),
    Timed { from: f64, to: f64, text: &'static str },
}

impl Bar {
    fn feed(&mut self, line: &str, t: f64) {
        if let Bar::Install(s) = self {
            s.feed(line, t);
        }
    }

    /// The whole bar at `t`, and the text under it.
    fn at(&self, t: f64) -> (f64, &'static str) {
        match self {
            Bar::Install(s) => (install_overall(s.fraction(t)), stage_text(s.stage())),
            Bar::Timed { from, to, text } => (from + (to - from) * (t / (t + 120.0)).min(0.9), text),
        }
    }
}

const NETWORK: &[&str] = &[
    "could not download",
    "could not resolve host",
    "failed to connect",
    "unable to access",
    "connection timed out",
    "network is unreachable",
    "connected to the internet",
    "check the internet connection",
    "newconnectionerror",
    "could not find a version that satisfies",
    "failed to download",
];

const PLAYER: &[&str] = &["not enough free disk space", "command line tools are missing", "homebrew's build tools are missing", "homebrew for apple silicon is missing", "python 3.12 missing"];

/// Why the install failed, from the step it stopped at and its last lines
/// (tools/install.sh's "ERROR:" lines, as the window's installError tells
/// them apart).
pub fn classify(stage: Option<&str>, tail: &[String]) -> Exit {
    let text = tail.join("\n").to_ascii_lowercase();
    let has = |n: &[&str]| n.iter().any(|x| text.contains(x));
    if has(&["another install is already running"]) {
        Exit::Running
    } else if has(PLAYER) {
        Exit::NeedsPlayer
    } else if has(NETWORK) || stage == Some("sources") {
        Exit::Sources
    } else if has(&["the disc is not mounted"]) {
        Exit::Copy
    } else {
        Exit::Build
    }
}

/// A child's output, for the headless prepare: every line printed
/// (log_line), the bar moved, progress lines as it moves, the last lines
/// kept for classify, and the exit code sent on.
struct Headless {
    st: Mutex<HeadlessState>,
    done: Mutex<Option<mpsc::Sender<i32>>>,
    t0: Instant,
}

struct HeadlessState {
    bar: Bar,
    rep: Reporter,
    tail: VecDeque<String>,
    errors: Vec<String>,
}

impl Headless {
    fn tick(&self) {
        let t = self.t0.elapsed().as_secs_f64();
        let mut st = self.st.lock().unwrap();
        let (f, text) = st.bar.at(t);
        if let Some(l) = st.rep.update(f, text) {
            say(&l);
        }
    }
}

impl OutputSink for Headless {
    fn line(&self, raw: &str) {
        let line = log_line(raw);
        say(&line);
        {
            let mut st = self.st.lock().unwrap();
            st.bar.feed(&line, self.t0.elapsed().as_secs_f64());
            if let Some(e) = line.strip_prefix("ERROR:") {
                st.errors.push(e.trim().to_string());
            }
            st.tail.push_back(line);
            if st.tail.len() > 400 {
                st.tail.pop_front();
            }
        }
        self.tick();
    }
    fn exit(&self, code: i32) {
        if let Some(tx) = self.done.lock().unwrap().take() {
            let _ = tx.send(code);
        }
    }
}

/// How a child run ended: its code, the step it stopped at (the install's),
/// its last lines and the reason to show (its last "ERROR:" line, else the
/// step's text and the code).
struct Ended {
    code: i32,
    stage: Option<&'static str>,
    tail: Vec<String>,
    why: String,
}

/// Run a child (started by `start`, which hands its output to the sink) with
/// its output on stdout and `bar` moving from where `rep` left it, also
/// every five seconds inside a long step; the reporter comes back for what
/// follows.
fn run_child(start: impl FnOnce(Arc<dyn OutputSink>) -> Result<thread::JoinHandle<()>, String>, bar: Bar, rep: Reporter) -> (Reporter, Ended) {
    let (tx, rx) = mpsc::channel();
    let sink = Arc::new(Headless { st: Mutex::new(HeadlessState { bar, rep, tail: VecDeque::new(), errors: Vec::new() }), done: Mutex::new(Some(tx)), t0: Instant::now() });
    sink.tick();
    let ended = match start(sink.clone() as Arc<dyn OutputSink>) {
        Ok(t) => t,
        Err(e) => {
            let rep = std::mem::take(&mut sink.st.lock().unwrap().rep);
            return (rep, Ended { code: -1, stage: None, tail: Vec::new(), why: format!("Couldn't start it: {e}") });
        }
    };
    let stop = Arc::new(AtomicBool::new(false));
    let ticker = {
        let (sink, stop) = (sink.clone(), stop.clone());
        thread::spawn(move || {
            while !stop.load(Ordering::SeqCst) {
                for _ in 0..50 {
                    if stop.load(Ordering::SeqCst) {
                        return;
                    }
                    thread::sleep(std::time::Duration::from_millis(100));
                }
                sink.tick();
            }
        })
    };
    let code = rx.recv().unwrap_or(-1);
    let _ = ended.join();
    stop.store(true, Ordering::SeqCst);
    let _ = ticker.join();

    let mut st = sink.st.lock().unwrap();
    if let Bar::Install(s) = &mut st.bar {
        s.finish(code == 0);
    }
    let stage = match &st.bar {
        Bar::Install(s) => s.stage(),
        Bar::Timed { .. } => None,
    };
    let text = st.bar.at(0.0).1;
    let why = st.errors.last().cloned().unwrap_or_else(|| format!("{text} failed (code {code})."));
    let tail = st.tail.iter().cloned().collect();
    let rep = std::mem::take(&mut st.rep);
    (rep, Ended { code, stage, tail, why })
}

/// One headless prepare at a time: an exclusive lock on <dir>/prepare.lock,
/// held while the returned file is open (the system drops it when the
/// process ends, however it ends). None: another one holds it.
fn take_lock(dir: &Path) -> Result<Option<fs::File>, String> {
    fs::create_dir_all(dir).map_err(|e| format!("{}: {e}", dir.display()))?;
    let p = dir.join("prepare.lock");
    let f = fs::OpenOptions::new().create(true).truncate(false).write(true).open(&p).map_err(|e| format!("{}: {e}", p.display()))?;
    match f.try_lock() {
        Ok(()) => Ok(Some(f)),
        Err(fs::TryLockError::WouldBlock) => Ok(None),
        Err(fs::TryLockError::Error(e)) => Err(format!("{}: {e}", p.display())),
    }
}

/// This game's build is running (started anywhere: the launcher, tools/run.sh,
/// a probe): a process whose command line has build/BCUS98132/
/// HeavenlySwordRecomp. Not the name alone: other ports' games are called
/// <Something>Recomp too, and only this title's build folder is
/// build/BCUS98132. Only looked at.
fn game_running() -> bool {
    if cfg!(windows) {
        return process_running(GAME_EXE);
    }
    Command::new("pgrep")
        .args(["-f", &game_pattern()])
        .stdout(Stdio::null())
        .stderr(Stdio::null())
        .status()
        .is_ok_and(|s| s.success())
}

/// game_running's pgrep pattern (extended regular expression): the build's
/// path at the start of an argument, the executable's name ending it.
fn game_pattern() -> String {
    format!("(^|[ /])build/{TITLE_ID}/{GAME_EXE}( |$)")
}

fn same_dir(a: &Path, b: &Path) -> bool {
    a.canonicalize().ok().zip(b.canonicalize().ok()).is_some_and(|(a, b)| a == b)
}

/// `--prepare`'s process: run_prepare, then on a failure what its exit code
/// means to the player as the last line. Returns the exit code.
pub fn prepare_main(game: Option<&Path>) -> i32 {
    let e = run_prepare(game);
    if e != Exit::Ok {
        say(&format!("Exit code {}: {}", e.code(), e.says()));
    }
    e.code()
}

/// `--prepare --game <copy>`: see the module's comment. Prints progress and
/// log lines on stdout; never opens a window.
pub fn run_prepare(game: Option<&Path>) -> Exit {
    let mut rep = Reporter::default();
    // the bar moves only once there is something to install or build
    let checking = has_finished_build(&src_dir());
    let at = |f: f64| if checking { CHECK_AT } else { f };
    rep.say(at(0.0), "Checking your copy of the game");
    if !cfg!(target_os = "macos") || !host_supported() {
        rep.fail("This port builds and runs on a Mac (Apple silicon) only.");
        return Exit::NeedsPlayer;
    }
    let Some(game) = game else {
        rep.fail("No copy of the game given: --game <your Heavenly Sword BCUS98132 disc image or folder>.");
        if under_recomplauncher() {
            say(&wrong_input_line("Pick your Heavenly Sword disc (BCUS98132) first."));
        }
        return Exit::Copy;
    };
    // read only so far: nothing is written before the copy is known good
    let (copy, version) = match check_copy(game) {
        Ok(c) => c,
        Err(e) => {
            rep.fail(&e);
            if under_recomplauncher() {
                say(&wrong_input_line(&e));
            }
            return Exit::Copy;
        }
    };
    say(&format!("Your copy: {} ({TITLE_ID}{})", game.display(), if version.is_empty() { String::new() } else { format!(", version {version}") }));

    let _lock = match take_lock(&data_root()) {
        Ok(Some(f)) => f,
        Ok(None) => {
            rep.fail("Another setup of Heavenly Sword is already running.");
            return Exit::Running;
        }
        Err(e) => {
            rep.fail(&format!("Couldn't write the launcher's folder: {e}"));
            return Exit::Failed;
        }
    };
    if game_running() {
        rep.fail("Heavenly Sword is running: close it, then set it up again.");
        return Exit::Running;
    }

    // the disc, remembered as the launcher's own (Game > Disc)
    if let GameCopy::Image(img) = &copy {
        rep.say(at(0.01), "Mounting your disc image");
        if let Err(e) = attach_image(img) {
            rep.fail(&format!("Your disc image wouldn't mount: {e}"));
            return Exit::Copy;
        }
    }
    match remember_disc(game) {
        Ok(root) => say(&format!("The disc: {}", root.display())),
        Err(e) => {
            rep.fail(&format!("Couldn't remember the disc in the launcher's settings: {e}"));
            return Exit::Failed;
        }
    }

    // Apple's Command Line Tools: their installer needs the player
    rep.say(at(0.02), "Checking Apple's Command Line Tools");
    if !clt_installed() {
        let opened = open_clt_installer().is_ok();
        rep.fail(if opened {
            "Apple's Command Line Tools are needed: finish their installer (it just opened), then set the game up again."
        } else {
            "Apple's Command Line Tools are needed: run xcode-select --install in Terminal, then set the game up again."
        });
        return Exit::NeedsPlayer;
    }

    // Homebrew's build tools (the window's Install the build tools)
    rep.say(at(DEPS_FROM), "Checking the build tools (Homebrew)");
    let Some(brew) = find_brew() else {
        rep.fail(if intel_brew_only() { INTEL_BREW } else { "Homebrew is needed for the build tools: install it from brew.sh, then set the game up again." });
        return Exit::NeedsPlayer;
    };
    let missing = brew_missing();
    if !missing.is_empty() {
        say(&format!("$ brew install {}", missing.join(" ")));
        let cmd = brew_install_command(&brew, &missing);
        let (r, end) = run_child(|sink| spawn_streamed(cmd, sink), Bar::Timed { from: DEPS_FROM, to: DEPS_TO, text: "Installing the build tools with Homebrew" }, rep);
        rep = r;
        if end.code != 0 {
            let net = classify(None, &end.tail) == Exit::Sources;
            rep.fail(&format!("Installing the build tools failed: {} Run brew install {} in Terminal to see why.", end.why, missing.join(" ")));
            return if net { Exit::Sources } else { Exit::NeedsPlayer };
        }
    }

    // the install's own checkout: the newest sources (a checkout of the
    // player's own, set by hand or found elsewhere, is left as it is)
    let st = load_settings_file();
    if let Some(root) = port_root(&st).filter(|r| r.join("tools/rebuild.sh").is_file() && same_dir(r, &src_dir())) {
        let src = update::sources(&root, false);
        if src.git && !src.upstream.is_empty() && src.dirty == 0 {
            say(&format!("$ git -C {} pull --ff-only", root.display()));
            let cmd = pull_command(&root);
            let (r, end) = run_child(|sink| spawn_streamed(cmd, sink), Bar::Timed { from: at(PULL_AT), to: at(PULL_AT), text: "Getting the newest sources" }, rep);
            rep = r;
            if end.code != 0 {
                say("Couldn't get the newest sources (no connection?): using the ones already here.");
            }
            // still the sources the last build was made from: a new release
            // of the app alone needs no new build
            if built_from(&root, &update::head(&root)) {
                let l = rep.force(1.0, "Already built");
                say(&l);
                return Exit::Ok;
            }
        }
    }

    // the window's Install the game, with its output here
    rep.say(INSTALL_FROM, stage_text(None));
    let job = match install_job() {
        Ok(j) => j,
        Err(InstallRefusal::Clt) => {
            rep.fail("Apple's Command Line Tools are needed: run xcode-select --install, then set the game up again.");
            return Exit::NeedsPlayer;
        }
        Err(InstallRefusal::NoDisc) => {
            rep.fail("Your disc isn't mounted: pick your disc image again.");
            return Exit::Copy;
        }
        Err(InstallRefusal::Other(e)) => {
            rep.fail(&e);
            return Exit::Failed;
        }
    };
    let root = job.at.clone();
    let moved = if given_data().is_some() { forget_moved_build(&root) } else { Ok(()) };
    if let Err(e) = moved.and_then(|_| clear_done(&root)) {
        rep.fail(&format!("Couldn't write in the build's folder: {e}"));
        return Exit::Failed;
    }
    let (mut rep, end) = run_child(|sink| spawn_install(job, sink).map(|(_, t)| t), Bar::Install(StepTracker::default()), rep);
    if end.code != 0 {
        rep.fail(&end.why);
        say(&format!("The install's log: {}", install_log_path().display()));
        return classify(end.stage, &end.tail);
    }
    let b = resolve_builds(&root);
    if !b.ok {
        rep.fail(&format!("The build ended, but {} is missing.", b.missing.join(", ")));
        return Exit::Build;
    }
    if let Err(e) = write_done(&root, &update::head(&root)) {
        rep.fail(&format!("Couldn't write in the build's folder: {e}"));
        return Exit::Failed;
    }
    let l = rep.force(1.0, "Ready to play");
    say(&l);
    Exit::Ok
}

/// Start a command whose output is piped, its output to `sink`.
fn spawn_streamed(mut cmd: Command, sink: Arc<dyn OutputSink>) -> Result<thread::JoinHandle<()>, String> {
    let child = cmd.spawn().map_err(|e| e.to_string())?;
    Ok(stream_output(child, None, sink))
}

/// `--game <copy>` before a direct start: checked, attached when it is an
/// image, and remembered as the disc.
fn use_game(game: Option<&Path>) -> Result<(), (Exit, String)> {
    let Some(g) = game else { return Ok(()) };
    let (copy, _) = check_copy(g).map_err(|e| (Exit::Copy, e))?;
    if let GameCopy::Image(img) = &copy {
        attach_image(img).map_err(|e| (Exit::Copy, format!("the disc image wouldn't mount: {e}")))?;
    }
    remember_disc(g).map_err(|e| (Exit::Failed, e))?;
    Ok(())
}

/// `--play` under RecompLauncher: the copy given with `--game` remembered,
/// then the window's Play (play_run: the settings, the save backup, the
/// disc), and the launcher's process replaced by the game's (exec_game).
/// Returns an exit code only when the game could not start.
pub fn play_direct(game: Option<&Path>) -> i32 {
    let refuse = |e: Exit, why: &str| {
        eprintln!("[launcher] --play: {why}");
        e.code()
    };
    if let Err((e, why)) = use_game(game) {
        return refuse(e, &why);
    }
    if let Err(e) = require_supported_host() {
        return refuse(Exit::NeedsPlayer, &e);
    }
    if game_running() {
        return refuse(Exit::Running, "the game is already running");
    }
    let s = load_settings_file();
    // caffeinate is started beside the game rather than in front of it, so
    // the process that is exec'd is the game itself
    let mut no_caffeinate = s.clone();
    no_caffeinate.keep_awake = false;
    let (run, facts) = match play_run(&no_caffeinate, false) {
        Ok(r) => r,
        Err(PlayRefusal::NotBuilt(e)) => return refuse(Exit::NotBuilt, &e),
        Err(PlayRefusal::Disc(e)) => return refuse(Exit::Copy, &e),
        Err(PlayRefusal::Other(e)) => return refuse(Exit::Failed, &e),
    };
    if let Some(e) = &facts.backup_error {
        eprintln!("[launcher] --play: the save backup failed: {e}");
    }
    exec_game(run, s.keep_awake)
}

/// The launcher's process replaced by the game's (exec): its output in
/// last.log of the folder it runs in, and `caffeinate` beside it when the
/// settings keep the Mac awake. Returns an exit code only when it could not
/// start (on Windows: the game's own).
fn exec_game(run: GameRun, keep_awake: bool) -> i32 {
    let refuse = |e: Exit, why: &str| {
        eprintln!("[launcher] --play: {why}");
        e.code()
    };
    let log_path = run.log_path();
    let (out, err) = match fs::File::create(&log_path).and_then(|f| f.try_clone().map(|g| (f, g))) {
        Ok(f) => f,
        Err(e) => return refuse(Exit::Failed, &format!("{}: {e}", log_path.display())),
    };
    let mut cmd = game_command(&run.argv, &run.env, &run.dir);
    cmd.stdout(out).stderr(err);
    eprintln!("[launcher] --play: starting the game, log {}", log_path.display());
    #[cfg(unix)]
    {
        use std::os::unix::process::CommandExt;
        if keep_awake && Path::new("/usr/bin/caffeinate").is_file() {
            // waits for this process id, which the game keeps
            let _ = Command::new("/bin/sh")
                .args(["-c", "/usr/bin/caffeinate -i -w \"$1\" >/dev/null 2>&1 &", "sh", &std::process::id().to_string()])
                .stdin(Stdio::null())
                .status();
        }
        let e = cmd.exec();
        refuse(Exit::Failed, &format!("{}: {e}", run.argv[0]))
    }
    #[cfg(not(unix))]
    {
        let _ = keep_awake;
        match cmd.status() {
            Ok(st) => st.code().unwrap_or(Exit::Failed.code()),
            Err(e) => refuse(Exit::Failed, &format!("{}: {e}", run.argv[0])),
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn tmp(tag: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("hs-prep-{tag}-{}", std::process::id()));
        let _ = fs::remove_dir_all(&d);
        fs::create_dir_all(&d).unwrap();
        d
    }

    fn args(v: &[&str]) -> Vec<String> {
        std::iter::once("launcher").chain(v.iter().copied()).map(String::from).collect()
    }

    fn profile() -> serde_json::Value {
        serde_json::from_str(include_str!("../../../recomplauncher.json")).unwrap()
    }

    #[test]
    fn command_line() {
        assert_eq!(mode(&args(&["--prepare", "--game", "/x/hs.iso"]), false), Mode::Prepare { game: Some("/x/hs.iso".into()) });
        assert_eq!(mode(&args(&["--game=/x/disc", "--prepare"]), true), Mode::Prepare { game: Some("/x/disc".into()) });
        assert_eq!(mode(&args(&["--prepare"]), false), Mode::Prepare { game: None });
        assert_eq!(mode(&args(&["--prepare", "--game"]), false), Mode::Prepare { game: None });
        assert_eq!(mode(&args(&["--prepare", "--game", ""]), false), Mode::Prepare { game: None });
        // --play opens the window, unless RecompLauncher started it
        assert_eq!(mode(&args(&["--play"]), false), Mode::Window { game: None });
        assert_eq!(mode(&args(&["--play", "--exit-with-game"]), false), Mode::Window { game: None });
        assert_eq!(mode(&args(&["--play", "--game", "/a b/hs.iso"]), true), Mode::PlayDirect { game: Some("/a b/hs.iso".into()) });
        assert_eq!(mode(&args(&["--game", "/x"]), true), Mode::Window { game: Some("/x".into()) });
        assert_eq!(mode(&args(&[]), true), Mode::Window { game: None });
        assert_eq!(mode(&args(&["--view", "settings"]), false), Mode::Window { game: None });
        // the program's own name is never an argument
        assert_eq!(mode(&["--prepare".to_string()], false), Mode::Window { game: None });
    }

    /// recomplauncher.json's start and prepare run this launcher, inside the
    /// .app tauri builds (productName, the crate's binary), with arguments
    /// that ask for the headless modes.
    #[test]
    fn profile_runs_this_launcher() {
        let p = profile();
        let conf: serde_json::Value = serde_json::from_str(include_str!("../tauri.conf.json")).unwrap();
        let program = format!("{}.app/Contents/MacOS/{}", conf["productName"].as_str().unwrap(), env!("CARGO_PKG_NAME"));
        let strs = |v: &serde_json::Value| v.as_array().unwrap().iter().map(|a| a.as_str().unwrap().replace("{input:game}", "/x/hs.iso")).collect::<Vec<_>>();
        for part in ["start", "prepare"] {
            assert_eq!(strs(&p[part]["program"]), [program.clone()], "{part}");
        }
        let argv = |part: &str| std::iter::once("launcher".to_string()).chain(strs(&p[part]["args"])).collect::<Vec<_>>();
        assert_eq!(mode(&argv("start"), true), Mode::PlayDirect { game: Some("/x/hs.iso".into()) });
        assert_eq!(mode(&argv("prepare"), true), Mode::Prepare { game: Some("/x/hs.iso".into()) });
        // the disc is the "game" input (the SDK's inputs; the old top-level
        // "game" object is deprecated), as a folder or an .iso file
        let input = &p["inputs"][0];
        assert_eq!(input["id"].as_str(), Some("game"));
        assert!(p.get("game").is_none(), "the deprecated top-level game is back");
        assert_eq!(input["check"]["ids"][0].as_str(), Some(TITLE_ID));
        assert!(input["label"].as_str().unwrap().contains(TITLE_ID));
        let kinds: Vec<_> = input["formats"].as_array().unwrap().iter().map(|f| f["type"].as_str().unwrap()).collect();
        assert_eq!(kinds, ["folder", "file"]);
        // the folders are the launcher's data folder (data_root with
        // RECOMPLAUNCHER_DATA, which is {data})
        let data = "{data}";
        assert_eq!(p["config"][0]["file"][0]["path"].as_str(), Some(format!("{data}/launcher.json").as_str()));
        assert_eq!(p["folders"]["logs"][0]["path"].as_str(), Some(data));
        assert_eq!(p["folders"]["saves"][0]["path"].as_str(), Some(format!("{data}/dev_hdd0/home/{}/savedata", saves::PORT_USER).as_str()));
        let shaders = default_shader_cache(Some(Path::new(data)));
        let clear = p["actions"].as_array().unwrap().iter().find(|a| a["id"] == "shaders").unwrap()["clear"].as_str().unwrap();
        let (folder, sub) = clear.split_once('/').unwrap();
        assert_eq!(Path::new(p["folders"][folder][0]["path"].as_str().unwrap()).join(sub), shaders);
        // done is the marker, in the build folder of the install's own sources
        assert_eq!(p["prepare"]["done"], serde_json::json!([format!("{data}/src/build/{TITLE_ID}/{DONE_MARKER}")]));
        assert!(game_pattern().contains("build/BCUS98132/HeavenlySwordRecomp"));
    }

    #[test]
    fn exit_codes_are_distinct_and_in_the_profile() {
        let codes: std::collections::BTreeSet<i32> = Exit::ALL.iter().map(|e| e.code()).collect();
        assert_eq!(codes.len(), Exit::ALL.len());
        assert_eq!(Exit::Ok.code(), 0);
        // recomplauncher.json says each one to the player, word for word
        let p = profile();
        let said = p["exit_codes"].as_object().unwrap();
        assert_eq!(said.len(), Exit::ALL.len());
        for e in Exit::ALL {
            assert_eq!(said[&e.code().to_string()].as_str(), Some(e.says()), "{e:?}");
        }
        assert_eq!(classify(Some("lift"), &["ERROR: another install is already running in /x (process 12). Wait for it, or stop it, and run this again.".into()]), Exit::Running);
        assert_eq!(classify(Some("setup"), &["ERROR: could not download the decryption keys from GitHub (timed out).".into()]), Exit::Sources);
        assert_eq!(classify(Some("setup"), &["  Retrying (Retry(total=4)) after connection broken by 'NewConnectionError(...)'".into()]), Exit::Sources);
        assert_eq!(classify(Some("sources"), &["fatal: something".into()]), Exit::Sources);
        assert_eq!(classify(Some("sources"), &["ERROR: could not download the port's sources. Check the internet connection and try again.".into()]), Exit::Sources);
        assert_eq!(classify(None, &["ERROR: not enough free disk space: 3 GB free, about 6 GB are needed. Free some space and run this again.".into()]), Exit::NeedsPlayer);
        assert_eq!(classify(None, &["ERROR: Homebrew's build tools are missing: brew install ninja (Homebrew itself: https://brew.sh), then run this again.".into()]), Exit::NeedsPlayer);
        // install.sh's line and the launcher's own (INTEL_BREW) are both the player's to fix
        assert_eq!(classify(Some("deps"), &["ERROR: Homebrew for Apple Silicon is missing: this Mac's Homebrew (/usr/local) is the one for Intel Macs, and the game builds with Apple Silicon libraries from /opt/homebrew. Install Homebrew from https://brew.sh (on this Mac it goes to /opt/homebrew), then run this again.".into()]), Exit::NeedsPlayer);
        assert_eq!(classify(None, &[INTEL_BREW.into()]), Exit::NeedsPlayer);
        assert_eq!(classify(Some("stage"), &["ERROR: the disc is not mounted: mount your Heavenly Sword (BCUS98132) disc image, or put it at game_iso/, and run this again.".into()]), Exit::Copy);
        assert_eq!(classify(Some("build"), &["ninja: build stopped: subcommand failed.".into()]), Exit::Build);
        assert_eq!(classify(Some("lift"), &[]), Exit::Build);
    }

    /// RecompLauncher edits launcher.json with the profile's settings: every
    /// key is one of Settings' own, every value it writes reads back as that
    /// value through the launcher's own reader (parse_settings), the defaults
    /// are the launcher's, and a file holding only the profile's keys (one
    /// RecompLauncher made before the launcher ever ran) reads as the
    /// defaults plus those keys.
    #[test]
    fn profile_settings_round_trip() {
        let p = profile();
        let ours = serde_json::to_value(Settings::default()).unwrap();
        // numbers as numbers (an f32 setting comes back as 0.05000000074...)
        let same = |a: &serde_json::Value, b: &serde_json::Value| match (a.as_f64(), b.as_f64()) {
            (Some(x), Some(y)) => (x - y).abs() < 1e-6,
            _ => a == b,
        };
        let read_back = |file: &serde_json::Value| serde_json::to_value(parse_settings(&file.to_string()).expect("launcher.json no longer reads")).unwrap();
        let groups: Vec<&str> = p["groups"].as_array().unwrap().iter().map(|g| g["id"].as_str().unwrap()).collect();
        let mut only_profile = serde_json::Map::new();
        let mut n = 0;
        for s in p["settings"].as_array().unwrap() {
            let id = s["id"].as_str().unwrap();
            assert!(groups.contains(&s["group"].as_str().unwrap()), "{id}: no such group");
            for (k, v) in s["defaults"].as_object().unwrap() {
                let want: serde_json::Value = serde_json::from_str(v.as_str().unwrap()).unwrap();
                assert!(same(&ours[k], &want), "{id}: default of {k} is {} here, {want} in the profile", ours[k]);
            }
            let mut writes: Vec<(String, serde_json::Value)> = Vec::new();
            for c in s["choices"].as_array().into_iter().flatten() {
                for (k, v) in c["set"].as_object().unwrap() {
                    writes.push((k.clone(), serde_json::from_str(v.as_str().unwrap()).unwrap_or_else(|e| panic!("{id}: {k}={v}: {e}"))));
                }
            }
            if let Some(sl) = s.get("slider") {
                let k = sl["key"].as_str().unwrap().to_string();
                for x in ["min", "max", "step"] {
                    writes.push((k.clone(), serde_json::json!(sl[x])));
                }
            }
            if let Some(w) = s.get("when") {
                for (k, v) in w.as_object().unwrap() {
                    assert!(ours.get(k).is_some(), "{id}: when {k} is not a launcher setting");
                    let _: serde_json::Value = serde_json::from_str(v.as_str().unwrap()).unwrap();
                }
            }
            assert!(!writes.is_empty(), "{id}");
            for (k, v) in writes {
                assert!(ours.get(&k).is_some(), "{id}: {k} is not a launcher setting");
                // the launcher's own file with this one key changed
                let mut file = ours.clone();
                file[&k] = v.clone();
                let back = read_back(&file);
                assert!(same(&back[&k], &v), "{id}: {k}={v} reads back as {}", back[&k]);
                // and written again by the launcher, unchanged
                assert!(same(&read_back(&back)[&k], &v), "{id}: {k}={v} changes when the launcher saves");
                only_profile.insert(k, v);
                n += 1;
            }
        }
        assert!(n > 20, "{n} values checked");
        let back = read_back(&serde_json::Value::Object(only_profile.clone()));
        for (k, v) in &only_profile {
            assert!(same(&back[k], v), "{k}: {v} reads back as {} from a file of the profile's keys only", back[k]);
        }
        assert_eq!(back["portDir"], ours["portDir"], "the rest stays the launcher's default");
    }

    #[test]
    fn progress_lines() {
        assert_eq!(progress_line(0.25, "Translating  the\ngame's code"), "progress 0.250 Translating the game's code");
        assert_eq!(progress_line(1.7, "x"), "progress 1.000 x");
        assert_eq!(progress_line(-1.0, "x"), "progress 0.000 x");
        assert_eq!(wrong_input_line("That disc is BCES00065,\n not this one."), "wrong-input game That disc is BCES00065, not this one.");
        // RecompLauncher reads "progress <n> <text>": a script line must not pass for one
        assert_eq!(log_line("progress 0.5 fake"), "  progress 0.5 fake");
        assert_eq!(log_line("\x1b[1m==> lift\x1b[0m"), "==> lift");

        let mut r = Reporter::default();
        assert_eq!(r.update(0.1, "a").as_deref(), Some("progress 0.100 a"));
        assert_eq!(r.update(0.102, "a"), None, "under half a percent");
        assert_eq!(r.update(0.05, "b").as_deref(), Some("progress 0.102 b"), "never back");
        assert_eq!(r.update(0.2, "b").as_deref(), Some("progress 0.200 b"));
        assert_eq!(r.force(0.0, "failed"), "progress 0.200 failed");
        assert_eq!(r.update(1.0, "failed").as_deref(), Some("progress 1.000 failed"));
    }

    /// The output of "Install the game" on a fresh Mac, step by step
    /// (install_script's sources, tools/install.sh, tools/rebuild.sh's bold
    /// "==> <step>" lines).
    const INSTALL: &[&str] = &[
        "$ tools/install.sh   # in /x/src",
        "==> sources (the port, from GitHub)",
        "  at v0.1.0",
        "==> setup (the toolkit, Python and the disc keys)",
        "setup_toolkit: cloning https://github.com/sp00nznet/ps3recomp",
        "\x1b[1m==> stage\x1b[0m",
        "\x1b[1m==> decrypt\x1b[0m",
        "\x1b[1m==> analyse\x1b[0m",
        "\x1b[1m==> lift\x1b[0m",
        "[12/24] lifting unit 12",
        "\x1b[1m==> spu\x1b[0m",
        "\x1b[1m==> build\x1b[0m",
        "[812/1490] Building CXX object",
        "\x1b[1m==> done\x1b[0m",
        "==> done",
    ];

    #[test]
    fn install_steps_move_the_bar_forward() {
        let mut bar = Bar::Install(StepTracker::default());
        let mut rep = Reporter::default();
        rep.update(0.0, "Checking your copy of the game");
        rep.update(DEPS_FROM, "Checking the build tools (Homebrew)");
        // the build tools, then the pull: timed bars between their points
        let deps = Bar::Timed { from: DEPS_FROM, to: DEPS_TO, text: "x" };
        for t in [0.0, 10.0, 600.0, 1e9] {
            let (f, _) = deps.at(t);
            assert!((DEPS_FROM..DEPS_TO).contains(&f), "{f}");
            rep.update(f, "x");
        }
        assert_eq!(Bar::Timed { from: PULL_AT, to: PULL_AT, text: "y" }.at(50.0).0, PULL_AT);
        let mut last = rep.last();
        let mut stages = Vec::new();
        for (i, l) in INSTALL.iter().enumerate() {
            let t = i as f64 * 600.0;
            bar.feed(l, t);
            for dt in [0.0, 60.0, 599.0] {
                let (f, text) = bar.at(t + dt);
                assert!((INSTALL_FROM..=INSTALL_TO).contains(&f), "{l}: {f}");
                rep.update(f, text);
                assert!(rep.last() >= last, "{l}: {} < {last}", rep.last());
                last = rep.last();
            }
            let Bar::Install(s) = &bar else { unreachable!() };
            if let Some(s) = s.stage() {
                if stages.last() != Some(&s) {
                    stages.push(s);
                }
            }
        }
        assert_eq!(stages, STEP_IDS);
        let Bar::Install(mut steps) = bar else { unreachable!() };
        steps.finish(true);
        assert!((steps.fraction(1e9) - 1.0).abs() < 1e-9);
        assert!(install_overall(1.0) == INSTALL_TO && install_overall(0.0) == INSTALL_FROM && DEPS_TO < PULL_AT && PULL_AT < INSTALL_FROM);
        assert_eq!(rep.force(1.0, "Ready to play"), "progress 1.000 Ready to play");

        // an existing checkout, everything done before: no sources line,
        // skipped steps, and the bar still only moves on
        let mut s2 = StepTracker::default();
        for l in ["==> setup (the toolkit, Python and the disc keys)", "==> stage (the EBOOT is there, skipped)", "==> decrypt (the EBOOT is decrypted, skipped)", "==> lift (done before with the same inputs, skipped)"] {
            s2.feed(l, 0.0);
        }
        assert_eq!(s2.stage(), Some("lift"));
        assert!(s2.fraction(0.0) > 0.1);
        s2.feed("==> [3/5] something", 1.0);
        // a failure keeps the step it stopped at
        s2.finish(false);
        assert_eq!(s2.stage(), Some("lift"));
        // lines that only look like steps change nothing (Homebrew's own
        // "==> Fetching" among them)
        let mut s3 = StepTracker::default();
        for l in ["==>lift", "==> LIFT", "  ==> lift", "==> lifting", "progress 0.5 lift", "==> Fetching downloads for: ninja", "==> Pouring ninja"] {
            s3.feed(l, 0.0);
        }
        assert_eq!(s3.stage(), None);
    }

    /// The marker is there only for a finished build, and only the commit it
    /// was built from counts as already built.
    #[test]
    fn done_marker_follows_the_build() {
        let d = tmp("done");
        let build = d.join(BUILD_DIR);
        fs::create_dir_all(&build).unwrap();
        fs::create_dir_all(d.join("game")).unwrap();
        assert!(!built_from(&d, "abc") && !has_finished_build(&d));
        clear_done(&d).expect("nothing to take away is fine");
        fs::write(build.join(GAME_EXE), "x").unwrap();
        fs::write(d.join("game/EBOOT.elf"), "x").unwrap();
        assert!(!built_from(&d, "abc") && !has_finished_build(&d), "a build from before the marker is gone through once");
        write_done(&d, "abc").unwrap();
        assert!(built_from(&d, "abc") && has_finished_build(&d));
        assert!(!built_from(&d, "abd"), "newer sources are built");
        assert!(!built_from(&d, ""), "sources whose commit can't be read are built");
        fs::remove_file(d.join("game/EBOOT.elf")).unwrap();
        assert!(!built_from(&d, "abc") && !has_finished_build(&d));
        fs::write(d.join("game/EBOOT.elf"), "x").unwrap();
        clear_done(&d).unwrap();
        assert!(!built_from(&d, "abc") && !has_finished_build(&d), "a build cut short never looks finished");
        write_done(&d, "").unwrap();
        assert!(!built_from(&d, ""));
        fs::remove_dir_all(&d).unwrap();
    }

    /// A configured build that was moved is configured again; one where it
    /// was, also through a link, keeps its configuration.
    #[test]
    fn moved_build_is_configured_again() {
        let d = tmp("moved");
        let old = d.join("old library/src");
        let configured = |root: &Path| root.join(BUILD_DIR).join("CMakeCache.txt").exists() || root.join(BUILD_DIR).join("build.ninja").exists();
        fs::create_dir_all(old.join(BUILD_DIR)).unwrap();
        fs::create_dir_all(old.join("port")).unwrap();
        forget_moved_build(&old).expect("never configured is fine");
        fs::write(old.join(BUILD_DIR).join("build.ninja"), "x").unwrap();
        fs::write(old.join(BUILD_DIR).join(GAME_EXE), "x").unwrap();
        fs::write(old.join(BUILD_DIR).join("CMakeCache.txt"), format!("A:PATH=x\nCMAKE_HOME_DIRECTORY:INTERNAL={}\nB:PATH=y\n", s(&old.join("port")))).unwrap();
        forget_moved_build(&old).unwrap();
        assert!(configured(&old));
        #[cfg(unix)]
        {
            let link = d.join("link");
            std::os::unix::fs::symlink(d.join("old library"), &link).unwrap();
            forget_moved_build(&link.join("src")).unwrap();
            assert!(configured(&old), "the same folder through a link");
        }
        let new = d.join("new library/src");
        fs::create_dir_all(d.join("new library")).unwrap();
        fs::rename(&old, &new).unwrap();
        // a folder at the old place is another one
        fs::create_dir_all(old.join("port")).unwrap();
        forget_moved_build(&new).unwrap();
        assert!(!new.join(BUILD_DIR).join("CMakeCache.txt").exists() && !new.join(BUILD_DIR).join("build.ninja").exists());
        assert!(new.join(BUILD_DIR).join(GAME_EXE).exists(), "the game stays");
        fs::remove_dir_all(&d).unwrap();
    }

    /// The window's Install and Rebuild take the marker away and bring it back
    /// only after a good end, and keep a setup out meanwhile.
    #[test]
    fn window_builds_keep_the_marker() {
        struct Exits(Mutex<Vec<i32>>);
        impl OutputSink for Exits {
            fn line(&self, _: &str) {}
            fn exit(&self, code: i32) {
                self.0.lock().unwrap().push(code);
            }
        }
        let d = tmp("window-marker");
        let root = d.join("src");
        fs::create_dir_all(root.join(BUILD_DIR)).unwrap();
        fs::create_dir_all(root.join("game")).unwrap();
        fs::write(root.join(BUILD_DIR).join(GAME_EXE), "x").unwrap();
        fs::write(root.join("game/EBOOT.elf"), "x").unwrap();
        let exits = Arc::new(Exits(Mutex::new(Vec::new())));
        let read = || fs::read_to_string(done_marker(&root)).ok();

        // some steps only: the commit it had comes back, after a good end
        write_done(&root, "abc").unwrap();
        let s = keep_marker_in(Some(&d), &root, false, exits.clone()).unwrap();
        assert_eq!(read(), None);
        assert!(take_lock(&d).unwrap().is_none(), "a setup waits");
        assert!(keep_marker_in(Some(&d), &root, true, exits.clone()).is_err());
        s.exit(0);
        assert_eq!(read().as_deref(), Some("abc\n"));
        assert!(take_lock(&d).unwrap().is_some());

        // stopped or failed: no marker
        keep_marker_in(Some(&d), &root, false, exits.clone()).unwrap().exit(-1);
        assert_eq!(read(), None);
        // and some steps alone don't make a build finished that wasn't
        keep_marker_in(Some(&d), &root, false, exits.clone()).unwrap().exit(0);
        assert_eq!(read(), None);

        // a build that was moved is configured again
        let cache = root.join(BUILD_DIR).join("CMakeCache.txt");
        fs::create_dir_all(root.join(BUILD_DIR)).unwrap();
        fs::write(&cache, "CMAKE_HOME_DIRECTORY:INTERNAL=/old/src/port\n").unwrap();

        // everything: the commit checked out
        let git = |args: &[&str]| assert!(Command::new("git").arg("-C").arg(&root).args(args).output().unwrap().status.success(), "{args:?}");
        git(&["init", "-q"]);
        git(&["-c", "user.name=t", "-c", "user.email=t@t", "-c", "commit.gpgsign=false", "commit", "-q", "--allow-empty", "-m", "one"]);
        keep_marker_in(Some(&d), &root, true, exits.clone()).unwrap().exit(0);
        assert!(!cache.exists());
        assert!(built_from(&root, &update::head(&root)));

        // no data folder given: nothing is written, a marker left there goes
        fs::write(&cache, "CMAKE_HOME_DIRECTORY:INTERNAL=/old/src/port\n").unwrap();
        keep_marker_in(None, &root, true, exits.clone()).unwrap().exit(0);
        assert!(cache.exists());
        assert_eq!(read(), None);
        assert_eq!(*exits.0.lock().unwrap(), [0, -1, 0, 0, 0]);
        fs::remove_dir_all(&d).unwrap();
    }

    /// While a finished build is checked the bar prints one number between 0
    /// and 1, then 1: RecompLauncher opens no window for that.
    #[test]
    fn checking_stays_on_one_number() {
        let mut rep = Reporter::default();
        let mut lines: Vec<String> = ["Checking your copy of the game", "Mounting your disc image", "Checking the build tools (Homebrew)"].iter().filter_map(|t| rep.update(CHECK_AT, t)).collect();
        let pull = Bar::Timed { from: CHECK_AT, to: CHECK_AT, text: "Getting the newest sources" };
        for t in [0.0, 5.0, 300.0] {
            let (f, text) = pull.at(t);
            lines.extend(rep.update(f, text));
        }
        assert_eq!(lines.len(), 4);
        assert!(lines.iter().all(|l| l.starts_with("progress 0.010 ")), "{lines:?}");
        assert_eq!(rep.force(1.0, "Already built"), "progress 1.000 Already built");
    }

    #[test]
    fn one_prepare_at_a_time() {
        let d = tmp("lock");
        let first = take_lock(&d).unwrap();
        assert!(first.is_some());
        assert!(take_lock(&d).unwrap().is_none(), "a second prepare is refused");
        drop(first);
        assert!(take_lock(&d).unwrap().is_some(), "the lock goes with its holder");
        fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn running_game_pattern() {
        // ERE as pgrep -f reads it, checked here with a tiny matcher for the
        // two alternations the pattern has
        let p = game_pattern();
        assert_eq!(p, format!("(^|[ /])build/BCUS98132/{GAME_EXE}( |$)"));
        let matches = |cmdline: &str| {
            let core = "build/BCUS98132/HeavenlySwordRecomp";
            cmdline.match_indices(core).any(|(i, _)| {
                let before = i == 0 || matches!(cmdline.as_bytes()[i - 1], b' ' | b'/');
                let after = cmdline[i + core.len()..].is_empty() || cmdline[i + core.len()..].starts_with(' ');
                before && after
            })
        };
        assert!(matches("/Users/a/hs/build/BCUS98132/HeavenlySwordRecomp /Users/a/hs/game/EBOOT.elf"));
        assert!(matches("/usr/bin/caffeinate -i /x/src/build/BCUS98132/HeavenlySwordRecomp /x/src/game/EBOOT.elf"));
        assert!(matches("build/BCUS98132/HeavenlySwordRecomp game/EBOOT.elf"));
        assert!(!matches("/x/build/BCUS98120/ResistanceRecomp /x/game/EBOOT.elf"), "another port's game");
        assert!(!matches("/x/build/BCUS98132/HeavenlySwordRecompOld"));
        assert!(!matches("/x/mybuild/BCUS98132/HeavenlySwordRecomp"));
    }

    fn sfb(id: &str) -> Vec<u8> {
        let mut d = vec![0u8; 0x600];
        d[..4].copy_from_slice(b".SFB");
        d[4..6].copy_from_slice(&[0, 1]);
        d[0x20..0x2B].copy_from_slice(b"HYBRID_FLAG");
        d[0x30..0x38].copy_from_slice(&[0, 0, 2, 0, 0, 0, 0, 0x20]);
        d[0x40..0x48].copy_from_slice(b"TITLE_ID");
        d[0x50..0x58].copy_from_slice(&[0, 0, 2, 0x20, 0, 0, 0, 0x10]);
        d[0x220..0x220 + id.len()].copy_from_slice(id.as_bytes());
        d
    }

    fn sfo(id: &str) -> Vec<u8> {
        saves::psf_write(&[
            saves::PsfEntry { key: "TITLE_ID".into(), fmt: saves::PSF_UTF8, data: format!("{id}\0").into_bytes(), max_len: 16 },
            saves::PsfEntry { key: "VERSION".into(), fmt: saves::PSF_UTF8, data: b"01.00\0".to_vec(), max_len: 8 },
        ])
    }

    /// A directory record: its extent, size, flags and name.
    fn rec(lba: u32, size: u32, dir: bool, name: &[u8]) -> Vec<u8> {
        let len = 33 + name.len() + (name.len() + 1) % 2;
        let mut r = vec![0u8; len];
        r[0] = len as u8;
        r[2..6].copy_from_slice(&lba.to_le_bytes());
        r[6..10].copy_from_slice(&lba.to_be_bytes());
        r[10..14].copy_from_slice(&size.to_le_bytes());
        r[14..18].copy_from_slice(&size.to_be_bytes());
        r[25] = if dir { 2 } else { 0 };
        r[32] = name.len() as u8;
        r[33..33 + name.len()].copy_from_slice(name);
        r
    }

    /// A small ISO 9660 image: the root (sector 18) with PS3_DISC.SFB
    /// (sector 19) and PS3_GAME/ (sector 20) holding PARAM.SFO (sector 21).
    fn fake_iso(sfb_id: &str, sfo_id: &str) -> Vec<u8> {
        let s = 2048usize;
        let mut img = vec![0u8; 22 * s + 2048];
        let (sfb, sfo) = (sfb(sfb_id), sfo(sfo_id));
        let pvd = &mut img[16 * s..17 * s];
        pvd[0] = 1;
        pvd[1..6].copy_from_slice(b"CD001");
        pvd[6] = 1;
        pvd[128..130].copy_from_slice(&2048u16.to_le_bytes());
        pvd[156..156 + 34].copy_from_slice(&rec(18, 2048, true, &[0]));
        let term = &mut img[17 * s..18 * s];
        term[0] = 255;
        term[1..6].copy_from_slice(b"CD001");
        let root: Vec<u8> = [rec(18, 2048, true, &[0]), rec(18, 2048, true, &[1]), rec(19, sfb.len() as u32, false, b"PS3_DISC.SFB;1"), rec(20, 2048, true, b"PS3_GAME")].concat();
        img[18 * s..18 * s + root.len()].copy_from_slice(&root);
        img[19 * s..19 * s + sfb.len()].copy_from_slice(&sfb);
        let game: Vec<u8> = [rec(20, 2048, true, &[0]), rec(18, 2048, true, &[1]), rec(21, sfo.len() as u32, false, b"PARAM.SFO;1")].concat();
        img[20 * s..20 * s + game.len()].copy_from_slice(&game);
        img[21 * s..21 * s + sfo.len()].copy_from_slice(&sfo);
        img
    }

    /// fake_iso's disc one level down: the root (sector 18) holds
    /// "HEAVENLY SWORD/" (sector 22: PS3_DISC.SFB and PS3_GAME/) and
    /// "UPDATE/" (sector 23: a package), as issue #1's image does.
    fn fake_nested_iso(sfb_id: &str, sfo_id: &str) -> Vec<u8> {
        let s = 2048usize;
        let mut img = fake_iso(sfb_id, sfo_id);
        img.resize(25 * s, 0);
        let sfb_len = sfb(sfb_id).len() as u32;
        img[18 * s..19 * s].fill(0);
        let root: Vec<u8> = [rec(18, 2048, true, &[0]), rec(18, 2048, true, &[1]), rec(22, 2048, true, b"HEAVENLY SWORD"), rec(23, 2048, true, b"UPDATE")].concat();
        img[18 * s..18 * s + root.len()].copy_from_slice(&root);
        let game: Vec<u8> = [rec(22, 2048, true, &[0]), rec(18, 2048, true, &[1]), rec(19, sfb_len, false, b"PS3_DISC.SFB;1"), rec(20, 2048, true, b"PS3_GAME")].concat();
        img[22 * s..22 * s + game.len()].copy_from_slice(&game);
        let upd: Vec<u8> = [rec(23, 2048, true, &[0]), rec(18, 2048, true, &[1]), rec(24, 16, false, b"PATCH.PKG;1")].concat();
        img[23 * s..23 * s + upd.len()].copy_from_slice(&upd);
        img
    }

    #[test]
    fn nested_disc_images() {
        let d = tmp("iso-nested");
        let good = d.join("Heavenly Sword + Update.iso");
        fs::write(&good, fake_nested_iso("BCUS-98132", "BCUS98132")).unwrap();
        assert_eq!(check_copy(&good).unwrap(), (GameCopy::Image(good.clone()), "01.00".to_string()));
        let other = d.join("eu.iso");
        fs::write(&other, fake_nested_iso("BCES-00065", "BCUS98132")).unwrap();
        assert!(check_copy(&other).unwrap_err().contains("BCES-00065"), "the nested PS3_DISC.SFB is checked");
        fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn nested_disc_folders() {
        let d = tmp("folder-nested");
        let top = d.join("mounted");
        let disc = top.join("Heavenly Sword");
        fs::create_dir_all(disc.join("PS3_GAME/USRDIR")).unwrap();
        fs::write(disc.join("PS3_GAME/PARAM.SFO"), sfo("BCUS98132")).unwrap();
        fs::write(disc.join("PS3_GAME/USRDIR/EBOOT.BIN"), b"x").unwrap();
        fs::write(disc.join("PS3_DISC.SFB"), sfb("BCUS-98132")).unwrap();
        // an update's PS3_GAME, first by name but no disc: passed over
        fs::create_dir_all(top.join("A Update/PS3_GAME")).unwrap();
        fs::write(top.join("A Update/PS3_GAME/PARAM.SFO"), sfo("BCUS98132")).unwrap();
        assert_eq!(check_copy(&top).unwrap().0, GameCopy::Folder(disc.clone()));
        assert_eq!(disc_root_of(&top), Some(disc.clone()));
        fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn sfb_ids() {
        assert_eq!(sfb_title_id(&sfb("BCUS-98132")).as_deref(), Some("BCUS-98132"));
        assert_eq!(id_key("BCUS-98132"), TITLE_ID);
        assert_eq!(sfb_title_id(b"not an sfb at all, not at all, not at all, not at all, no"), None);
        // an empty slot before TITLE_ID is passed over
        let mut gap = sfb("BCUS-98132");
        gap[0x20..0x40].fill(0);
        assert_eq!(sfb_title_id(&gap).as_deref(), Some("BCUS-98132"));
        let mut cut = sfb("BCUS-98132");
        cut.truncate(0x100);
        assert_eq!(sfb_title_id(&cut), None, "the value lies past the end");
    }

    #[test]
    fn disc_images() {
        let d = tmp("iso");
        let good = d.join("Heavenly Sword (USA).iso");
        fs::write(&good, fake_iso("BCUS-98132", "BCUS98132")).unwrap();
        assert_eq!(check_copy(&good).unwrap(), (GameCopy::Image(good.clone()), "01.00".to_string()));
        // found by its content, whatever its name
        let named = d.join("backup-07.img");
        fs::write(&named, fake_iso("BCUS-98132", "BCUS98132")).unwrap();
        assert!(check_copy(&named).is_ok());
        // another region, in PARAM.SFO or in PS3_DISC.SFB
        let other = d.join("eu.iso");
        fs::write(&other, fake_iso("BCES-00065", "BCES00065")).unwrap();
        assert!(check_copy(&other).unwrap_err().contains("BCES00065"));
        let mixed = d.join("mixed.iso");
        fs::write(&mixed, fake_iso("BCES-00065", "BCUS98132")).unwrap();
        assert!(check_copy(&mixed).unwrap_err().contains("BCES-00065"));
        // an image whose PARAM.SFO can't be read (still encrypted, or cut)
        let mut enc = fake_iso("BCUS-98132", "BCUS98132");
        enc[21 * 2048..22 * 2048].fill(0xA5);
        let enc_path = d.join("encrypted.iso");
        fs::write(&enc_path, enc).unwrap();
        assert!(check_copy(&enc_path).unwrap_err().contains("decrypted"));
        let plain = d.join("notes.iso");
        fs::write(&plain, vec![0u8; 40000]).unwrap();
        assert!(check_copy(&plain).unwrap_err().contains("isn't a disc image"));
        let small = d.join("tiny.iso");
        fs::write(&small, b"x").unwrap();
        assert!(check_copy(&small).is_err());
        // an ISO 9660 image of something else: no PS3_GAME
        let mut cd = fake_iso("BCUS-98132", "BCUS98132");
        let at = cd.windows(8).position(|w| w == b"PS3_GAME").unwrap();
        cd[at..at + 8].copy_from_slice(b"DOCS_DIR");
        let cd_path = d.join("cd.iso");
        fs::write(&cd_path, cd).unwrap();
        assert!(check_copy(&cd_path).unwrap_err().contains("no PS3_GAME"));
        assert!(check_copy(&d.join("missing.iso")).unwrap_err().contains("isn't there"));
        fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn disc_folders() {
        let d = tmp("folder");
        let disc = d.join("BCUS98132");
        assert!(check_copy(&disc).is_err());
        fs::create_dir_all(disc.join("PS3_GAME/USRDIR")).unwrap();
        assert!(check_copy(&disc).unwrap_err().contains("no PS3_GAME"));
        fs::write(disc.join("PS3_GAME/PARAM.SFO"), sfo("BCUS98132")).unwrap();
        assert!(check_copy(&disc).unwrap_err().contains("EBOOT.BIN"));
        fs::write(disc.join("PS3_GAME/USRDIR/EBOOT.BIN"), b"x").unwrap();
        fs::write(disc.join("PS3_DISC.SFB"), sfb("BCUS-98132")).unwrap();
        assert_eq!(check_copy(&disc).unwrap(), (GameCopy::Folder(disc.clone()), "01.00".to_string()));
        // PS3_GAME itself is taken for its disc
        assert_eq!(check_copy(&disc.join("PS3_GAME")).unwrap().0, GameCopy::Folder(disc.clone()));
        // another region, in either file
        fs::write(disc.join("PS3_DISC.SFB"), sfb("BCES-00065")).unwrap();
        assert!(check_copy(&disc).unwrap_err().contains("BCES-00065"));
        fs::remove_file(disc.join("PS3_DISC.SFB")).unwrap();
        assert!(check_copy(&disc).is_ok(), "PS3_DISC.SFB is not required in a folder");
        fs::write(disc.join("PS3_GAME/PARAM.SFO"), sfo("BCES00065")).unwrap();
        assert!(check_copy(&disc).unwrap_err().contains("BCES00065"));
        fs::remove_dir_all(&d).unwrap();
    }
}
