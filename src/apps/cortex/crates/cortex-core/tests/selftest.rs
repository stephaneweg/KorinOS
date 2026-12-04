//! L'essai partagé (src/selftest.rs), sur la machine de construction.

#[test]
fn selftest_passes() {
    let dir = std::env::temp_dir().join(format!("cortex-test-{}", std::process::id()));
    let checks = cortex_core::selftest::run(&dir);
    let bad: Vec<String> = checks.iter().filter(|c| !c.ok).map(|c| format!("{} : {}", c.name, c.detail)).collect();
    let _ = std::fs::remove_dir_all(&dir);
    assert!(bad.is_empty(), "échecs :\n{}", bad.join("\n"));
    assert!(checks.len() >= 11);
}

#[test]
fn query_quotes_words() {
    use cortex_core::index::fts_query;
    assert_eq!(fts_query("wifi coup").as_deref(), Some("\"wifi\" \"coup\"*"));
    assert_eq!(fts_query("  \"OR\" ( ").as_deref(), Some("\"OR\"*"));
    assert_eq!(fts_query(" :: "), None);
}
