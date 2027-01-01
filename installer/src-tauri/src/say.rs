//! The few words the app's own side shows itself, not through the page: the
//! titles and file kinds of the windows a file is chosen in. The page has the
//! chosen language (ui/i18n.js) and gives its words here at the start; with
//! none given, as in English, each is said as it is written.
//!
//! Everything else this side says is an answer to the page, in English, which
//! the page says in its language (trSaid).

use std::collections::HashMap;
use std::sync::RwLock;

static WORDS: RwLock<Option<HashMap<String, String>>> = RwLock::new(None);

/// The page's words for this side, by their English. A later call takes the
/// place of the one before
#[tauri::command]
pub fn say_in(words: HashMap<String, String>) {
    *WORDS.write().unwrap_or_else(|e| e.into_inner()) = Some(words);
}

/// `key` in the page's language, its English where there is none
pub fn say(key: &str) -> String {
    let words = WORDS.read().unwrap_or_else(|e| e.into_inner());
    words.as_ref().and_then(|w| w.get(key)).map_or_else(|| key.to_string(), String::clone)
}

/// The same, with `name` in the place of its {name}
pub fn say_name(key: &str, name: &str) -> String {
    say(key).replace("{name}", name)
}

#[cfg(test)]
mod tests {
    use super::*;

    /// English until the page gives its words, and English for a word it
    /// has none for
    #[test]
    fn words_come_from_the_page() {
        assert_eq!(say("Choose the video"), "Choose the video");
        assert_eq!(say_name("Choose your {name}", "gba_bios.bin"), "Choose your gba_bios.bin");
        say_in(HashMap::from([("Choose your {name}".to_string(), "Elige tu {name}".to_string())]));
        assert_eq!(say_name("Choose your {name}", "gba_bios.bin"), "Elige tu gba_bios.bin");
        assert_eq!(say("Choose the video"), "Choose the video");
        say_in(HashMap::new());
    }
}
