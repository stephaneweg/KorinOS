//
// job.h -- un travail dans un fil : ou il en est, l'arreter, savoir qu'il a fini.
//
#ifndef _webstudio_job_h
#define _webstudio_job_h

#include "base.h"
#include <atomic>
#include <pthread.h>

namespace ws {

class Hold							// un verrou, le temps d'un bloc
{
public:
	explicit Hold (pthread_mutex_t &m) : m_m (m) { pthread_mutex_lock (&m_m); }
	~Hold () { pthread_mutex_unlock (&m_m); }
	Hold (const Hold &) = delete;
private:
	pthread_mutex_t &m_m;
};

class Job
{
public:
	std::atomic<bool> stop { false };
	std::atomic<int> done { 0 }, total { 0 };
	~Job () { stop = true; wait (); }
	bool start (std::function<void ()> f)
	{
		wait ();
		m_f = f; stop = false; done = 0; total = 0;
		say ("");
		m_run = true;
		m_live = pthread_create (&m_t, 0, body, this) == 0;
		if (!m_live) m_run = false;
		return m_live;
	}
	bool busy () const { return m_run; }
	bool ended () { if (m_live && !m_run) { wait (); return true; } return false; }	// vrai une fois, a la fin
	void wait () { if (m_live) pthread_join (m_t, 0); m_live = false; }
	void say (const Str &s) { pthread_mutex_lock (&m_mx); m_what = s; pthread_mutex_unlock (&m_mx); }
	Str what () { pthread_mutex_lock (&m_mx); Str s = m_what; pthread_mutex_unlock (&m_mx); return s; }
private:
	std::function<void ()> m_f;
	std::atomic<bool> m_run { false };
	bool m_live = false;
	pthread_t m_t;
	pthread_mutex_t m_mx = PTHREAD_MUTEX_INITIALIZER;
	Str m_what;
	static void *body (void *p) { Job *j = (Job *) p; j->m_f (); j->m_run = false; return 0; }
};

} // namespace ws

#endif
