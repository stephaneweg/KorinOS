# Mots de passe

Gestionnaire de mots de passe de Korin OS (PC : il lui faut keyvault). La référence : `docs/MOTS-DE-PASSE.md`.

| Fichier | Rôle |
|---|---|
| `vault.h`, `vault.cpp` | les fiches, le chiffrement, le fichier (sans interface ; banc : `tools/testing/passwords/run.sh`) |
| `generate.cpp`, `words_*.inc` | le générateur, l'estimation de la solidité, les listes de mots (BIP-39, licence MIT) |
| `guard.cpp` | le fil à part : keyvault, le mot de passe de la session, les enregistrements |
| `main.cpp` | la fenêtre, les listes, la fiche, l'écran verrouillé, la copie secrète |
| `dialogs.cpp` | fiche, générateur, historique, secours, sauvegarde, préférences |
