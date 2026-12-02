//! What this library and the SDK say (`tracing`) goes to the plugin's log, a line at a time.

use std::ffi::{CString, c_char};
use std::io::Write;
use std::sync::OnceLock;

type LogFn = unsafe extern "C" fn(*const c_char);

static SINK: OnceLock<LogFn> = OnceLock::new();

/// Collects one event's text and hands its lines on when the event is done.
struct Line(Vec<u8>);

impl Write for Line {
    fn write(&mut self, bytes: &[u8]) -> std::io::Result<usize> {
        self.0.extend_from_slice(bytes);
        Ok(bytes.len())
    }

    fn flush(&mut self) -> std::io::Result<()> {
        Ok(())
    }
}

impl Drop for Line {
    fn drop(&mut self) {
        let Some(sink) = SINK.get() else { return };
        for line in String::from_utf8_lossy(&self.0).lines().filter(|line| !line.trim().is_empty()) {
            // A NUL inside would end the line early for the C side: left out.
            if let Ok(text) = CString::new(line.replace('\0', "")) {
                unsafe { sink(text.as_ptr()) };
            }
        }
    }
}

/// Sends everything from `info` up to `sink`. The first sink given stays; without one nothing is
/// installed and the lines go nowhere.
pub fn install(sink: Option<LogFn>) {
    let Some(sink) = sink else { return };
    if SINK.set(sink).is_err() {
        return;
    }
    let _ = tracing_subscriber::fmt()
        .with_writer(|| Line(Vec::new()))
        .with_ansi(false)
        .without_time()
        .with_target(false)
        .with_max_level(tracing::Level::INFO)
        .try_init();
}
