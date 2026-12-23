//
// report.h -- le rapport d'un site : chaque page demandee a son serveur, lue, verifiee. Sans UIKit ; dans un fil.
//
#ifndef _webstudio_report_h
#define _webstudio_report_h

#include "job.h"
#include "net.h"
#include "site.h"

namespace ws {

struct Finding { int rule = 0, line = -1, col = 0; Str page, a, b; };	// page : relative au site, ou une adresse ; line -1 : aucune
struct Report
{
	Str base, when, file;				// l'adresse lue ; la date ; le fichier ou il est garde
	int pages = 0, links = 0, ms = 0;
	long long bytes = 0;
	int error = NE_OK;
	Str detail;
	bool stopped = false;
	std::vector<Finding> found;
	int count (int level, int cat = -1) const;
};
void read_site (const Site &s, const Str &base, Job &j, Report &out);		// le site ouvert, par son serveur
void read_web (const Str &url, Job &j, Report &out, int most = 60);		// une autre adresse : ses pages, de lien en lien
bool save_report (const Str &root, Report &r);					// .webstudio/reports/<date>.tsv
bool load_report (const Str &file, Report &r, bool head = false);		// head : sans les remarques
std::vector<Report> old_reports (const Str &root);				// le plus recent d'abord, sans leurs remarques
void drop_report (const Str &file);

} // namespace ws

#endif
