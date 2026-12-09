# PocketTerm35 de Waveshare (le boîtier du Pi 4 de l'utilisateur, 09/12/2026)

- Boîtier portable du Pi 4B/5 : écran 3,5" 640 x 480 en **HDMI**, clavier par un **RP2040 en USB** (port OTG en
  hôte), batterie 3,7 V 5000 mAh avec « UPS ». Contacts à ressort sous la carte, sur les GPIO.
- Overlay de Waveshare (files.waveshare.com/wiki/common/3.5HDMI_E_DTBO.zip, waveshare-35dpi-4b.dtbo) : tactile
  **GT911 en 0x14 sur l'I2C 1** (GPIO 2/3), interruption GPIO 4 (0x5d aussi dans celui du Pi 5). Korin a ce pilote
  (`/etc/drivers.txt` i2c1:14 = gt911).
- **Batterie** : rien de documenté (ni puce, ni adresse). L'utilisateur se fie aux LED du boîtier pour l'instant.
  armpi 2026.11.48 : hwmanager écrit au journal « hwmanager : i2c1 : <adresses> » (balayage 0x08-0x77 au
  démarrage) ; avec `journal | grep -E "usbd|hwmanager"` (interfaces USB du RP2040), on saura si une jauge existe.
  Si oui : un service qui publie `korin.power.battery` (format d'acpid : « pct min secteur état profil auto »), la
  barre et quickmenu l'affichent déjà. Le bus I2C 1 est à un seul process (gt911 le prend) : lire la jauge depuis
  le même service ou partager le bus.
