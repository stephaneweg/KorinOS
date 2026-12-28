//
// app.h -- Mots de passe : ce que la fenêtre (main.cpp), ses dialogues (dialogs.cpp) et la garde (guard.cpp) partagent.
//
#pragma once
#include "vault.h"
#include <functional>
#include <uikit.h>

#define TR(s) ((const char *) ui_tr ((long) (s)))

extern struct ui_vars ui;
extern pw::Vault g_vault;

unsigned jet (int tj);
std::string fmt (const char *f, ...) __attribute__ ((format (printf, 1, 2)));
void say (const std::string &s);
void touch ();					// l'utilisateur est là : le délai du verrouillage repart
bool idle ();					// le délai est passé
unsigned strengthInk (int level);
const char *strengthName (int level);
void strengthBar (int x, int y, int w, double bits);
void secretCopy (const std::string &s, const char *what);	// hors de l'historique, effacé après le délai
void saveVault ();				// en arrière-plan

// ---- la garde (guard.cpp) : le coffre de Korin et le fichier, dans un fil à part -------------------------------------------------

enum Unlock { U_OK, U_NEW, U_WRONG, U_WAIT, U_NO_KEYVAULT, U_LOST, U_LOST_RESCUE, U_BAD_FILE, U_CANCELLED };
//	U_NEW : premier usage, coffre vide créé ; U_WRONG : mot de passe refusé ; U_WAIT : trop d'essais ;
//	U_LOST : le coffre de Korin n'a plus la clé du fichier ; U_LOST_RESCUE : pareil, mais le mot de passe de secours l'ouvre
Unlock unlockVault (const std::string &password);
bool rescueVault (const std::string &rescue);	// ouvre par le secours, et remet la clé dans le coffre de Korin
bool startOver ();				// un coffre vide ; l'ancien fichier est gardé à côté
bool accountHasPassword ();
bool vaultExists ();
void runSlow (const char *what, const std::function<void ()> &job);	// un petit dialogue pendant ce temps
void guardStart (const std::string &dir);
void guardSave (const pw::Vault &v);
void guardFlush ();				// attend la fin des enregistrements
bool guardFailed ();				// un enregistrement a échoué depuis le dernier appel
bool sessionLocked ();				// le coffre de Korin s'est refermé
std::string vaultPath ();
bool handOver (const std::string &what);	// une app déjà ouverte prend la demande (« fill », « show[\nfichier] ») ; sinon, c'est nous
std::string takeRequest ();			// la demande d'un second lancement ("" : aucune)

// ---- la petite fenêtre qui remplit (fill.cpp) : Ctrl+Alt+P, dans n'importe quel programme ------------------------------------------

extern long g_main, g_fill;			// les deux fenêtres (0 : fermée)
bool vaultOpen ();
void vaultOpened (Unlock u);			// ouverte par la petite fenêtre : l'app suit
void showMain ();
void fillShow ();
void fillHide ();
void fillEvent (long type);
void fillTheme ();
bool fillFailed ();				// la frappe n'a pas pu finir

// ---- les dialogues (dialogs.cpp) ---------------------------------------------------------------------------------------------------

void dialogTitle (const char *title);
bool askPassword (const char *title, const std::string &text, std::string &out, bool twice);	// twice : à choisir, deux fois
bool editEntry (pw::Entry &e, bool isNew);
bool generatorDialog (std::string *use);	// use : « Utiliser » le rend ; 0 : seulement copier
bool preferencesDialog ();
void historyDialog (const pw::Entry &e);
bool chooseRescue ();				// choisir, changer ou retirer le mot de passe de secours
void backupDialog ();
bool restoreDialog (const std::string &file);	// "" : demandé
