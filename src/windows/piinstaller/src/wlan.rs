//! Les réseaux Wi-Fi que Windows connaît (ses profils WLAN) : leur nom et leur clé, pour les copier sur la carte du
//! Pi (demande de l'utilisateur, 09/12/2026). L'installateur tourne en administrateur : WlanGetProfile rend alors la
//! clé en clair (WLAN_PROFILE_GET_PLAINTEXT_KEY). Le profil est un XML (WLANProfile) : SSID dans
//! SSIDConfig/SSID/name, sécurité dans authentication, clé dans sharedKey/keyMaterial.

/// un réseau connu de Windows
#[derive(Clone, Debug, Default, PartialEq)]
pub struct KnownWifi {
    pub ssid: String,
    pub key: String,
    /// open, WPA2PSK, WPAPSK, WPA3SAE, WPA2 (entreprise)…
    pub auth: String,
}

impl KnownWifi {
    /// ce que le pilote du Pi sait faire : ouvert, ou WPA/WPA2 personnel (clé de 8 à 63 caractères) ; pas WPA3 seul
    /// ni l'entreprise (802.1X)
    pub fn usable(&self) -> Result<(), &'static str> {
        match self.auth.as_str() {
            "open" => Ok(()),
            "WPAPSK" | "WPA2PSK" if (8..=63).contains(&self.key.chars().count()) => Ok(()),
            "WPAPSK" | "WPA2PSK" => Err("clé illisible"),
            "WPA3SAE" => Err("WPA3 seul : le Pi fait WPA2"),
            _ => Err("réseau d'entreprise"),
        }
    }
}

/// le texte entre <tag> et </tag> (le premier), entités XML décodées
fn xml_value(xml: &str, tag: &str) -> Option<String> {
    let a = format!("<{tag}>");
    let b = format!("</{tag}>");
    let i = xml.find(&a)? + a.len();
    let j = xml[i..].find(&b)? + i;
    Some(
        xml[i..j]
            .replace("&lt;", "<")
            .replace("&gt;", ">")
            .replace("&quot;", "\"")
            .replace("&apos;", "'")
            .replace("&amp;", "&"),
    )
}

/// un profil WLAN (XML) -> le réseau
pub fn parse_profile(xml: &str) -> Option<KnownWifi> {
    let cfg = &xml[xml.find("<SSIDConfig>")?..];
    let ssid = xml_value(cfg, "name")?;
    if ssid.is_empty() {
        return None;
    }
    // (une clé « protected » est chiffrée pour ce PC : sans les droits d'administrateur, Windows ne la donne pas en
    // clair ; elle ne sert à rien sur le Pi)
    let key = if xml_value(xml, "protected").as_deref() == Some("true") { String::new() } else { xml_value(xml, "keyMaterial").unwrap_or_default() };
    Some(KnownWifi { ssid, key, auth: xml_value(xml, "authentication").unwrap_or_default() })
}

/// les réseaux connus de Windows, sans doublon (un profil par carte Wi-Fi) ; vide sans carte Wi-Fi ou sans le
/// service WLAN
#[cfg(windows)]
pub fn known() -> Vec<KnownWifi> {
    use windows_sys::Win32::Foundation::HANDLE;
    use windows_sys::Win32::NetworkManagement::WiFi::*;
    let mut out: Vec<KnownWifi> = Vec::new();
    unsafe {
        let mut version = 0u32;
        let mut h: HANDLE = std::ptr::null_mut();
        if WlanOpenHandle(2, std::ptr::null(), &mut version, &mut h) != 0 {
            return out;
        }
        let mut ifs: *mut WLAN_INTERFACE_INFO_LIST = std::ptr::null_mut();
        if WlanEnumInterfaces(h, std::ptr::null(), &mut ifs) == 0 && !ifs.is_null() {
            let n = (*ifs).dwNumberOfItems as usize;
            let first = (*ifs).InterfaceInfo.as_ptr();
            for k in 0..n {
                let guid = (*first.add(k)).InterfaceGuid;
                let mut list: *mut WLAN_PROFILE_INFO_LIST = std::ptr::null_mut();
                if WlanGetProfileList(h, &guid, std::ptr::null(), &mut list) != 0 || list.is_null() {
                    continue;
                }
                let m = (*list).dwNumberOfItems as usize;
                let p0 = (*list).ProfileInfo.as_ptr();
                for i in 0..m {
                    let name = (*p0.add(i)).strProfileName;
                    let mut xml: windows_sys::core::PWSTR = std::ptr::null_mut();
                    let mut flags = WLAN_PROFILE_GET_PLAINTEXT_KEY;
                    let mut access = 0u32;
                    if WlanGetProfile(h, &guid, name.as_ptr(), std::ptr::null(), &mut xml, &mut flags, &mut access) != 0 || xml.is_null() {
                        continue;
                    }
                    let mut len = 0usize;
                    while *xml.add(len) != 0 {
                        len += 1;
                    }
                    let text = String::from_utf16_lossy(std::slice::from_raw_parts(xml, len));
                    WlanFreeMemory(xml as _);
                    if let Some(w) = parse_profile(&text) {
                        if !out.iter().any(|o| o.ssid == w.ssid) {
                            out.push(w);
                        }
                    }
                }
                WlanFreeMemory(list as _);
            }
            WlanFreeMemory(ifs as _);
        }
        WlanCloseHandle(h, std::ptr::null());
    }
    out
}

/// (hors de Windows : KORIN_PI_WIFI="ssid:clé:auth;…", pour voir la liste dans la fenêtre)
#[cfg(not(windows))]
pub fn known() -> Vec<KnownWifi> {
    std::env::var("KORIN_PI_WIFI")
        .unwrap_or_default()
        .split(';')
        .filter_map(|e| {
            let mut p = e.splitn(3, ':');
            let ssid = p.next()?.to_string();
            (!ssid.is_empty()).then(|| KnownWifi { ssid, key: p.next().unwrap_or("").into(), auth: p.next().unwrap_or("WPA2PSK").into() })
        })
        .collect()
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn profile() {
        let x = r#"<?xml version="1.0"?><WLANProfile xmlns="http://www.microsoft.com/networking/WLAN/profile/v1"><name>Maison</name><SSIDConfig><SSID><hex>4D</hex><name>Maison &amp; Co</name></SSID></SSIDConfig><MSM><security><authEncryption><authentication>WPA2PSK</authentication><encryption>AES</encryption></authEncryption><sharedKey><keyType>passPhrase</keyType><protected>false</protected><keyMaterial>abc&lt;12345</keyMaterial></sharedKey></security></MSM></WLANProfile>"#;
        let w = parse_profile(x).unwrap();
        assert_eq!(w, KnownWifi { ssid: "Maison & Co".into(), key: "abc<12345".into(), auth: "WPA2PSK".into() });
        assert!(w.usable().is_ok());
        let o = parse_profile("<WLANProfile><SSIDConfig><SSID><name>Gare</name></SSID></SSIDConfig><authentication>open</authentication></WLANProfile>").unwrap();
        assert!(o.usable().is_ok() && o.key.is_empty());
    }
}
