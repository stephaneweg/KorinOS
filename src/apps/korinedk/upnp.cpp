//
// upnp.cpp -- Korin EDK : demander à la box d'ouvrir nos ports : NAT-PMP (RFC 6886) d'abord, deux petits paquets ; sinon
// UPnP (SSDP, la description en XML, puis AddPortMapping en SOAP).
//
#include "core.h"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

namespace edk {

static sockaddr_in addrOf (u32 ip, u16 port)
{
	sockaddr_in a;
	memset (&a, 0, sizeof a);
	a.sin_family = AF_INET;
	a.sin_port = htons (port);
	a.sin_addr.s_addr = ip;
	return a;
}

static ssize_t waitUdp (int fd, u8 *p, size_t n, int ms)
{
	pollfd f { fd, POLLIN, 0 };
	return ::poll (&f, 1, ms) > 0 ? ::recv (fd, p, n, MSG_DONTWAIT) : -1;
}

static bool natPmp (u32 gw, u16 tcp, u16 udp, u32 life, u32 &pub, const std::atomic<bool> *quit)
{
	int fd = ::socket (AF_INET, SOCK_DGRAM, 0);
	if (fd < 0) return false;
	sockaddr_in a = addrOf (gw, 5351);
	auto ask = [&] (const std::vector<u8> &q, u8 *r, size_t want) {
		for (int t = 0, ms = 250; t < 3 && !(quit && *quit); t++, ms *= 2)
		{
			::sendto (fd, q.data (), q.size (), 0, (sockaddr *) &a, sizeof a);
			ssize_t n = waitUdp (fd, r, 64, ms);
			if (n >= (ssize_t) want && r[1] == (u8) (q[1] | 128)) return r[2] == 0 && r[3] == 0;
		}
		return false;
	};
	u8 r[64];
	bool ok = ask ({ 0, 0 }, r, 12);
	if (ok) memcpy (&pub, r + 8, 4);
	for (int k = 1; ok && k <= 2; k++)
	{
		u16 p = k == 1 ? udp : tcp;
		ok = ask ({ 0, (u8) k, 0, 0, (u8) (p >> 8), (u8) p, life ? (u8) (p >> 8) : (u8) 0, life ? (u8) p : (u8) 0,
			(u8) (life >> 24), (u8) (life >> 16), (u8) (life >> 8), (u8) life }, r, 16);
		if (ok && life && (r[10] << 8 | r[11]) != p) ok = false;	// (un autre port : personne ne le saurait)
	}
	::close (fd);
	return ok;
}

static bool http (const std::string &url, const std::string &action, const std::string &type, const std::string &body, std::string &out)
{
	if (url.compare (0, 7, "http://") != 0) return false;
	size_t s = url.find ('/', 7);
	std::string host = url.substr (7, s == std::string::npos ? s : s - 7), path = s == std::string::npos ? "/" : url.substr (s);
	size_t c = host.find (':');
	u32 ip;
	if (!ipParse (host.substr (0, c), ip) || !isLan (ip)) return false;
	u16 port = c == std::string::npos ? 80 : (u16) atoi (host.c_str () + c + 1);
	int fd = ::socket (AF_INET, SOCK_STREAM, 0);
	if (fd < 0) return false;
	timeval tv { 5, 0 };
	setsockopt (fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
	setsockopt (fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
	sockaddr_in a = addrOf (ip, port);
	if (::connect (fd, (sockaddr *) &a, sizeof a) != 0) { ::close (fd); return false; }
	std::string q = (body.empty () ? "GET " : "POST ") + path + " HTTP/1.0\r\nHost: " + host + "\r\nConnection: close\r\n";
	if (!body.empty ()) q += "Content-Type: text/xml; charset=\"utf-8\"\r\nSOAPAction: \"" + type + "#" + action + "\"\r\nContent-Length: " + std::to_string (body.size ()) + "\r\n";
	q += "\r\n" + body;
	::send (fd, q.data (), q.size (), MSG_NOSIGNAL);
	out.clear ();
	char b[4096];
	ssize_t n;
	while (out.size () < 300000 && (n = ::recv (fd, b, sizeof b, 0)) > 0) out.append (b, (size_t) n);
	::close (fd);
	return out.compare (0, 5, "HTTP/") == 0 && out.compare (8, 4, " 200") == 0;
}

static std::string tagText (const std::string &x, const char *tag, size_t from = 0)
{
	std::string o = std::string ("<") + tag + ">";
	size_t a = x.find (o, from);
	if (a == std::string::npos) return "";
	a += o.size ();
	size_t b = x.find ("</", a);
	return b == std::string::npos ? "" : x.substr (a, b - a);
}

static bool findGateway (u32 gw, std::string &url, std::string &type, const std::atomic<bool> *quit)
{
	int fd = ::socket (AF_INET, SOCK_DGRAM, 0);
	if (fd < 0) return false;
	std::string loc;
	u32 multi = 0;
	ipParse ("239.255.255.250", multi);
	for (int t = 0; t < 2 && loc.empty () && !(quit && *quit); t++)
	{
		for (u32 to : { multi, gw }) for (const char *st : { "urn:schemas-upnp-org:device:InternetGatewayDevice:1", "upnp:rootdevice" })
		{
			std::string q = std::string ("M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 2\r\nST: ") + st + "\r\n\r\n";
			sockaddr_in a = addrOf (to, 1900);
			::sendto (fd, q.data (), q.size (), 0, (sockaddr *) &a, sizeof a);
		}
		for (int k = 0; k < 10; k++)
		{
			u8 b[2048];
			ssize_t n = waitUdp (fd, b, sizeof b, 500);
			if (n <= 0) continue;
			std::string r ((char *) b, (size_t) n), l = lower (r);
			size_t p = l.find ("\nlocation:");
			if (p == std::string::npos) continue;
			p += 10;
			while (p < r.size () && r[p] == ' ') p++;
			std::string u = r.substr (p, r.find_first_of ("\r\n", p) - p), x;
			if (u.find ("//" + ipText (gw)) == std::string::npos && l.find ("gateway") == std::string::npos) continue;
			if (!http (u, "", "", "", x)) continue;
			for (const char *s : { "urn:schemas-upnp-org:service:WANIPConnection:2", "urn:schemas-upnp-org:service:WANIPConnection:1", "urn:schemas-upnp-org:service:WANPPPConnection:1" })
			{
				size_t at = x.find (std::string (s) + "<");
				if (at == std::string::npos) continue;
				std::string cu = tagText (x, "controlURL", at), base = tagText (x, "URLBase");
				if (cu.empty ()) continue;
				if (base.empty ()) base = u.substr (0, u.find ('/', 7));
				while (!base.empty () && base.back () == '/') base.pop_back ();
				url = cu.compare (0, 7, "http://") == 0 ? cu : base + (cu[0] == '/' ? "" : "/") + cu;
				type = s;
				loc = u;
				break;
			}
			if (!loc.empty ()) break;
		}
	}
	::close (fd);
	return !loc.empty ();
}

static bool soap (const std::string &url, const std::string &type, const std::string &action, const std::string &args, std::string &out)
{
	return http (url, action, type, "<?xml version=\"1.0\"?>\r\n<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
		"s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:" + action + " xmlns:u=\"" + type + "\">" + args +
		"</u:" + action + "></s:Body></s:Envelope>\r\n", out);
}

static std::string s_url, s_type, s_how;
static std::mutex s_mu;

std::string mapPorts (u32 ip, u32 gw, u16 tcp, u16 udp, u32 &pub, const std::atomic<bool> &quit)
{
	std::lock_guard<std::mutex> l (s_mu);
	s_how = "";
	if (natPmp (gw, tcp, udp, 86400, pub, &quit)) return s_how = "NAT-PMP";
	if (quit || !findGateway (gw, s_url, s_type, &quit)) return "";
	std::string r;
	for (int k = 0; k < 2; k++)
	{
		std::string port = std::to_string (k ? udp : tcp), proto = k ? "UDP" : "TCP";
		bool ok = false;
		for (const char *life : { "0", "86400" })	// (certaines box ne veulent pas d'une durée infinie, d'autres rien d'autre)
			if (!ok) ok = soap (s_url, s_type, "AddPortMapping", "<NewRemoteHost></NewRemoteHost><NewExternalPort>" + port + "</NewExternalPort><NewProtocol>" + proto +
				"</NewProtocol><NewInternalPort>" + port + "</NewInternalPort><NewInternalClient>" + ipText (ip) +
				"</NewInternalClient><NewEnabled>1</NewEnabled><NewPortMappingDescription>Korin EDK</NewPortMappingDescription><NewLeaseDuration>" + life + "</NewLeaseDuration>", r);
		if (!ok) return "";
	}
	if (soap (s_url, s_type, "GetExternalIPAddress", "", r)) ipParse (tagText (r, "NewExternalIPAddress"), pub);
	return s_how = "UPnP";
}

void unmapPorts (u32, u32 gw, u16 tcp, u16 udp)
{
	std::lock_guard<std::mutex> l (s_mu);
	u32 pub;
	std::string r;
	if (s_how == "NAT-PMP") natPmp (gw, tcp, udp, 0, pub, 0);
	if (s_how == "UPnP") for (int k = 0; k < 2; k++)
		soap (s_url, s_type, "DeletePortMapping", "<NewRemoteHost></NewRemoteHost><NewExternalPort>" + std::to_string (k ? udp : tcp) + "</NewExternalPort><NewProtocol>" + (k ? "UDP" : "TCP") + "</NewProtocol>", r);
	s_how = "";
}

} // namespace edk
