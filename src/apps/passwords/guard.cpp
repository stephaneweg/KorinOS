//
// guard.cpp -- Mots de passe : le coffre de Korin (keyvault) et le fichier des fiches. Tout ce qui peut attendre (Argon2, le
// disque, la carte du coffre) se fait dans un seul fil, jamais dans celui de la fenêtre.
//
#include "app.h"
#include "../../lib/keyvault/keyvault.h"
#include <atomic>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <openssl/crypto.h>
#include <pwd.h>
#include <string.h>
#include <sys/stat.h>
#include <thread>
#include <time.h>
#include <unistd.h>
using namespace pw;

static std::mutex s_lock;
static std::condition_variable s_wake, s_done;
static std::deque<std::function<void ()>> s_jobs;
static bool s_busy;
static std::atomic<bool> s_failed, s_locked, s_watch;
static std::string s_dir;
static const char KEY_NAME[] = "vault-key";

// un second lancement écrit sa demande dans « request » ; l'app ouverte la prend (le fichier disparaît)
static std::mutex s_askLock;
static std::string s_ask;
static void listen ()
{
	std::string f = s_dir + "/request", t;
	for (;; usleep (200000))
		if (!access (f.c_str (), F_OK) && readFile (f, t))
		{
			unlink (f.c_str ());
			{ std::lock_guard<std::mutex> l (s_askLock); s_ask = t; }
			usleep (800000);
			std::lock_guard<std::mutex> l (s_askLock);
			if (s_ask.empty () || !g_main) continue;
			unsigned long m[64] = { 8, (unsigned long) g_main };	// (un dialogue est ouvert : WS_OP_RAISE le montre ; la demande suivra)
			KV_SYSCALL (0x51, m, 0);
		}
}
std::string takeRequest ()
{
	std::lock_guard<std::mutex> l (s_askLock);
	std::string t;
	t.swap (s_ask);
	return t;
}
bool handOver (const std::string &what)
{
	std::string run = s_dir + "/running", f = s_dir + "/request";
	if (!access (run.c_str (), F_OK) && writeFile (f, what))
		for (int i = 0; i < 16; i++) { usleep (50000); if (access (f.c_str (), F_OK)) return true; }
	unlink (f.c_str ());			// (personne : l'app d'avant s'est arrêtée sans le dire)
	writeFile (run, std::to_string (getpid ()));
	std::thread (listen).detach ();
	return false;
}

std::string vaultPath () { return s_dir + "/vault.kpw"; }
bool vaultExists () { return !access (vaultPath ().c_str (), F_OK); }

static void worker ()
{
	std::unique_lock<std::mutex> l (s_lock);
	for (;;)
	{
		if (s_jobs.empty ())
		{
			s_wake.wait_for (l, std::chrono::seconds (3));
			if (s_jobs.empty ())
			{				// (l'écran verrouillé ou la session changée referment le coffre : l'app suit)
				l.unlock ();
				if (s_watch && kv_status () == KVS_LOCKED) s_locked = true;
				l.lock ();
				continue;
			}
		}
		auto job = std::move (s_jobs.front ());
		s_jobs.pop_front ();
		s_busy = true;
		l.unlock ();
		job ();
		job = nullptr;
		l.lock ();
		s_busy = false;
		s_done.notify_all ();
	}
}
static void post (std::function<void ()> job)
{
	std::lock_guard<std::mutex> l (s_lock);
	s_jobs.push_back (std::move (job));
	s_wake.notify_one ();
}
void guardStart (const std::string &dir)
{
	s_dir = dir;
	mkdir (dir.c_str (), 0700);
	std::thread (worker).detach ();
}
void guardSave (const Vault &v)
{
	auto copy = std::make_shared<Vault> (v);
	post ([copy] { if (!copy->save (vaultPath ())) s_failed = true; });
}
void guardFlush ()
{
	std::unique_lock<std::mutex> l (s_lock);
	s_done.wait (l, [] { return s_jobs.empty () && !s_busy; });
}
bool guardFailed () { return s_failed.exchange (false); }
bool sessionLocked () { return s_locked.exchange (false); }

static std::atomic<bool> s_slow;
static long slow_tick (long d) { if (!s_slow) ui_dialog_close (d, 1); return 0; }
void runSlow (const char *what, const std::function<void ()> &job)
{
	s_slow = true;
	post ([&job] { job (); s_slow = false; });
	long d = ui_dialog_begin (380, 84, (long) what);
	ui_label (20, 30, 340, 24, (long) what, ULB_CENTER);
	ui_dialog_timer (d, (long) slow_tick, 40);
	while (s_slow) ui_dialog_run (d, 0, 0);		// (Échap ne l'arrête pas)
	ui_dialog_end (d);
	touch ();
}

// ---- ouvrir --------------------------------------------------------------------------------------------------------------------------

bool accountHasPassword ()
{
	struct passwd *p = getpwuid (getuid ());
	unsigned long m[64] = { 10 };			// AUTH_HASPW (src/svc/authd/authd.c)
	long c = KV_SYSCALL (KV_SVC_OPEN, "auth", 1000);
	if (c < 0 || !p || !p->pw_name) return false;
	size_t n = strnlen (p->pw_name, 100);
	memcpy ((char *) m + 48, p->pw_name, n);
	*(unsigned *) ((char *) m + 40) = (unsigned) n + 1;
	return KV_SYSCALL (KV_SVC_CALL, c, m) >= 0 && (long) m[0] == 1;
}
// le coffre de Korin ouvert, le mot de passe de la session vérifié
static Unlock openKeyvault (const std::string &password)
{
	long st = kv_status (), r;
	if (st < 0) return U_NO_KEYVAULT;
	// (un coffre qui n'existe pas encore naît par sa carte, qui vérifie le mot de passe : KV_UNLOCK le créerait avec n'importe lequel)
	if (st == KVS_NONE || !accountHasPassword ()) { char none[4]; r = kv_get (KEY_NAME, none, 0); if (r == -2 || r == -22 || r == -34) r = 0; }
	else r = kv_call_ (KV_UNLOCK, 0, password.c_str (), (long) password.size () + 1, 0, 0);
	return r >= 0 ? U_OK : r == KV_E_AGAIN ? U_WAIT : r == -125 ? U_CANCELLED : r == -13 ? U_WRONG : U_NO_KEYVAULT;
}
static bool newKey (Vault &v, bool create)
{
	u8 k[32];
	bool ok = randomBytes (k, 32) && (create ? v.create (k) : v.setDeviceKey (k)) && kv_set (KEY_NAME, k, 32) == 0 && v.save (vaultPath ());
	OPENSSL_cleanse (k, 32);
	if (!ok) v.close ();
	return ok;
}
static Unlock unlock (const std::string &password)
{
	Unlock u = openKeyvault (password);
	if (u != U_OK) return u;
	u8 k[32];
	long n = kv_get (KEY_NAME, k, 32);
	if (n < 0 && n != -2) return U_CANCELLED;	// (refusé à la carte : la clé est peut-être là, rien n'est perdu)
	Result r = g_vault.open (vaultPath (), n == 32 ? k : 0, 0);
	OPENSSL_cleanse (k, 32);
	if (r == NO_FILE) return newKey (g_vault, true) ? U_NEW : U_BAD_FILE;
	if (r == BAD_KEY)
	{
		bool dev = false, pass = false;
		return Vault::peek (vaultPath (), dev, pass) && pass ? U_LOST_RESCUE : U_LOST;
	}
	return r == OK ? U_OK : U_BAD_FILE;
}
Unlock unlockVault (const std::string &password)
{
	Unlock u = U_BAD_FILE;
	runSlow (TR ("Ouverture…"), [&] {
		u = unlock (password);
		s_locked = false;
		s_watch = u == U_OK || u == U_NEW;
	});
	return u;
}
bool rescueVault (const std::string &rescue)
{
	bool ok = false;
	runSlow (TR ("Ouverture…"), [&] {
		ok = g_vault.open (vaultPath (), 0, &rescue) == OK;
		if (ok) newKey (g_vault, false);
		ok = g_vault.isOpen;
		s_watch = ok;
	});
	return ok;
}
bool startOver ()
{
	bool ok = false;
	runSlow (TR ("Création…"), [&] {
		std::string keep = vaultPath () + "." + std::to_string ((long long) time (nullptr)) + ".old";
		ok = !vaultExists () || rename (vaultPath ().c_str (), keep.c_str ()) == 0;
		ok = ok && newKey (g_vault, true);
		s_watch = ok;
	});
	return ok;
}
