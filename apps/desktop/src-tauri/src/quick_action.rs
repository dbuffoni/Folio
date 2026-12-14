//! macOS "Auto-fill with Folio" Quick Action (FR-APP-20).
//!
//! Finder offers Quick Actions found in `~/Library/Services`. The workflow written here runs the Folio
//! binary with `--autofill <file>`: the single-instance plugin forwards that to a running Folio, or the
//! binary starts with it. It is installed per user on start-up (idempotent, only when it differs), and
//! never touches anything outside that one folder. The content is built on every platform so it is tested
//! on Linux; only the writing is macOS-specific.

// The content is built (and tested) on every platform, but only macOS installs it: elsewhere clippy sees it unused.
#![cfg_attr(not(target_os = "macos"), allow(dead_code))]

use std::path::Path;

pub const WORKFLOW_NAME: &str = "Auto-fill with Folio.workflow";

pub fn info_plist() -> String {
    r#"<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>NSServices</key>
	<array>
		<dict>
			<key>NSMenuItem</key>
			<dict>
				<key>default</key>
				<string>Auto-fill with Folio</string>
			</dict>
			<key>NSMessage</key>
			<string>runWorkflowAsService</string>
			<key>NSRequiredContext</key>
			<dict>
				<key>NSApplicationIdentifier</key>
				<string>com.apple.finder</string>
			</dict>
			<key>NSSendFileTypes</key>
			<array>
				<string>com.adobe.pdf</string>
			</array>
		</dict>
	</array>
</dict>
</plist>
"#
    .to_string()
}

/// The shell script of the action: files arrive as arguments; Folio is found by its bundle identifier.
pub fn script() -> String {
    r#"APP=$(/usr/bin/mdfind "kMDItemCFBundleIdentifier == 'io.github.folio.Folio'" | /usr/bin/head -n 1)
[ -n "$APP" ] || exit 1
for f in "$@"; do
  "$APP/Contents/MacOS/folio" --autofill "$f" &
done
"#
    .to_string()
}

fn xml_escape(s: &str) -> String {
    s.replace('&', "&amp;")
        .replace('<', "&lt;")
        .replace('>', "&gt;")
}

pub fn document_wflow() -> String {
    format!(
        r#"<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>AMApplicationBuild</key>
	<string>523</string>
	<key>AMApplicationVersion</key>
	<string>2.10</string>
	<key>AMDocumentVersion</key>
	<string>2</string>
	<key>actions</key>
	<array>
		<dict>
			<key>action</key>
			<dict>
				<key>AMAccepts</key>
				<dict>
					<key>Container</key>
					<string>List</string>
					<key>Optional</key>
					<true/>
					<key>Types</key>
					<array>
						<string>com.apple.cocoa.path</string>
					</array>
				</dict>
				<key>AMActionVersion</key>
				<string>2.0.3</string>
				<key>AMApplication</key>
				<array>
					<string>Automator</string>
				</array>
				<key>AMParameterProperties</key>
				<dict>
					<key>COMMAND_STRING</key>
					<dict/>
					<key>inputMethod</key>
					<dict/>
					<key>shell</key>
					<dict/>
					<key>source</key>
					<dict/>
				</dict>
				<key>AMProvides</key>
				<dict>
					<key>Container</key>
					<string>List</string>
					<key>Types</key>
					<array>
						<string>com.apple.cocoa.path</string>
					</array>
				</dict>
				<key>ActionBundlePath</key>
				<string>/System/Library/Automator/Run Shell Script.action</string>
				<key>ActionName</key>
				<string>Run Shell Script</string>
				<key>ActionParameters</key>
				<dict>
					<key>COMMAND_STRING</key>
					<string>{script}</string>
					<key>CheckedForUserDefaultShell</key>
					<true/>
					<key>inputMethod</key>
					<integer>1</integer>
					<key>shell</key>
					<string>/bin/bash</string>
					<key>source</key>
					<string></string>
				</dict>
				<key>BundleIdentifier</key>
				<string>com.apple.RunShellScript</string>
				<key>CFBundleVersion</key>
				<string>2.0.3</string>
				<key>CanShowSelectedItemsWhenRun</key>
				<false/>
				<key>CanShowWhenRun</key>
				<true/>
				<key>Category</key>
				<array>
					<string>AMCategoryUtilities</string>
				</array>
				<key>Class Name</key>
				<string>RunShellScriptAction</string>
				<key>InputUUID</key>
				<string>6F3C1C2E-7A3B-4C0F-9B7E-0E5D4A1F2B10</string>
				<key>OutputUUID</key>
				<string>8B1D7A44-2C5E-4F6A-A0D3-5E9C3B7A6D21</string>
				<key>UUID</key>
				<string>2D9E4B6C-1A8F-4D35-8C27-7B0A9E5F3C42</string>
			</dict>
		</dict>
	</array>
	<key>connectors</key>
	<dict/>
	<key>workflowMetaData</key>
	<dict>
		<key>serviceInputTypeIdentifier</key>
		<string>com.apple.Automator.fileSystemObject.PDF</string>
		<key>serviceOutputTypeIdentifier</key>
		<string>com.apple.Automator.nothing</string>
		<key>serviceProcessesInput</key>
		<integer>0</integer>
		<key>workflowTypeIdentifier</key>
		<string>com.apple.Automator.servicesMenu</string>
	</dict>
</dict>
</plist>
"#,
        script = xml_escape(&script())
    )
}

/// Writes the workflow under `services_dir` when it is missing or differs. Returns whether it wrote.
pub fn install(services_dir: &Path) -> std::io::Result<bool> {
    let contents = services_dir.join(WORKFLOW_NAME).join("Contents");
    let files = [
        (contents.join("Info.plist"), info_plist()),
        (contents.join("document.wflow"), document_wflow()),
    ];
    if files
        .iter()
        .all(|(p, c)| std::fs::read_to_string(p).is_ok_and(|have| have == *c))
    {
        return Ok(false);
    }
    std::fs::create_dir_all(&contents)?;
    for (path, content) in files {
        std::fs::write(path, content)?;
    }
    Ok(true)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn installs_once_and_only_rewrites_what_changed() {
        let dir = tempfile::tempdir().unwrap();
        assert!(install(dir.path()).unwrap());
        assert!(!install(dir.path()).unwrap());
        let wflow = dir
            .path()
            .join(WORKFLOW_NAME)
            .join("Contents/document.wflow");
        std::fs::write(&wflow, "stale").unwrap();
        assert!(install(dir.path()).unwrap());
        assert_eq!(std::fs::read_to_string(wflow).unwrap(), document_wflow());
    }

    #[test]
    fn the_action_passes_the_autofill_flag_and_only_offers_pdfs() {
        assert!(script().contains(crate::AUTOFILL_FLAG));
        assert!(document_wflow().contains("--autofill"));
        assert!(!document_wflow().contains("&lt;/"));
        assert!(info_plist().contains("com.adobe.pdf"));
    }
}
