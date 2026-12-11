/*=============================================================================
Blobby Volley 3 - a LAN match in lockstep (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

/* header include */
#include "LanSession.h"
#include "Story.h"

/* includes */
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>

#include <SDL.h>
#if defined(__ANDROID__)
#include <jni.h>
#endif

#if defined(_WIN32)
	#include <winsock2.h>
	#include <ws2tcpip.h>
	#include <iphlpapi.h>
	#if defined(_MSC_VER)
		#pragma comment(lib, "iphlpapi.lib")
	#endif
#else
	#include <arpa/inet.h>
	#include <netinet/in.h>
	#include <sys/socket.h>
	#include <unistd.h>
	#include <net/if.h>
	#include <sys/ioctl.h>
	#include <dlfcn.h>
	#include <ifaddrs.h>
#endif

#include "raknet/RakClient.h"
#include "raknet/RakServer.h"
#include "raknet/BitStream.h"
#include "raknet/PacketEnumerations.h"
#include "raknet/GetTime.h"

#include "BlobParts.h"
#include "Color.h"
#include "FileRead.h"
#include "FileSystem.h"
#include "FileWrite.h"
#include "IUserConfigReader.h"
#include "NetworkMessage.h"
#include "UserConfig.h"
#include "GenericIO.h"
#include "LanTrace.h"
#include "raknet/RakNetStatistics.h"

/* implementation */

// C++11: the constants passed by reference (the log) need a definition
constexpr unsigned short LanSession::PORT;
constexpr int LanSession::PROTOCOL;
constexpr int LanSession::PREFILL;
constexpr int LanSession::MAX_STEPS_PER_PACKET;

namespace
{
	void writeString(RakNet::BitStream& s, const std::string& text)
	{
		const unsigned short n = (unsigned short)std::min<std::size_t>(text.size(), 2000);
		s.Write(n);
		if (n)
			s.Write(text.data(), n);
	}

	bool readString(RakNet::BitStream& s, std::string& text)
	{
		unsigned short n = 0;
		if (!s.Read(n))
			return false;
		text.assign(n, '\0');
		return n == 0 || s.Read(&text[0], n);
	}

	void writePlayer(RakNet::BitStream& s, const LanPlayer& p)
	{
		writeString(s, p.name);
		s.Write(p.color);
		s.Write(p.oscillate);
		s.Write((unsigned char)std::min<std::size_t>(p.parts.size(), 16));
		for (std::size_t i = 0; i < p.parts.size() && i < 16; ++i)
			writeString(s, p.parts[i]);
		s.Write(p.glow);
		s.Write(p.aura);
		s.Write(p.darkAura);
	}

	bool readPlayer(RakNet::BitStream& s, LanPlayer& p)
	{
		unsigned char n = 0;
		if (!readString(s, p.name) || !s.Read(p.color) || !s.Read(p.oscillate) || !s.Read(n))
			return false;
		p.parts.clear();
		for (int i = 0; i < n; ++i)
		{
			std::string part;
			if (!readString(s, part))
				return false;
			// only the blob parts of the game (a path prefix under gfx/blob/)
			if (part.compare(0, 9, "gfx/blob/") == 0 && part.find("..") == std::string::npos)
				p.parts.push_back(part);
		}
		if (!s.Read(p.glow) || !s.Read(p.aura) || !s.Read(p.darkAura))
			return false;
		if (p.name.empty())
			p.name = "?";
		if (p.name.size() > 32)
			p.name.resize(32);
		return true;
	}

	void writeSettings(RakNet::BitStream& s, const LanSettings& c)
	{
		c.write(s);
	}

	bool readSettings(RakNet::BitStream& s, LanSettings& c)
	{
		return c.read(s);
	}

	struct InterfaceInfo
	{
		std::string name;
		std::string ip;
		std::string broadcast;
		std::string netmask;
		bool isUp = false;
		bool isLoopback = false;
		bool isCellular = false;
		bool isHotspot = false;
		bool isVpn = false;
	};

	std::vector<InterfaceInfo> getNetworkInterfaces()
	{
		std::vector<InterfaceInfo> list;

#if !defined(_WIN32)
		typedef int (*pfn_getifaddrs)(struct ifaddrs**);
		typedef void (*pfn_freeifaddrs)(struct ifaddrs*);

		static pfn_getifaddrs dyn_getifaddrs = (pfn_getifaddrs)dlsym(RTLD_DEFAULT, "getifaddrs");
		static pfn_freeifaddrs dyn_freeifaddrs = (pfn_freeifaddrs)dlsym(RTLD_DEFAULT, "freeifaddrs");

		if (dyn_getifaddrs && dyn_freeifaddrs)
		{
			struct ifaddrs* ifap = nullptr;
			if (dyn_getifaddrs(&ifap) == 0 && ifap)
			{
				for (struct ifaddrs* ifa = ifap; ifa != nullptr; ifa = ifa->ifa_next)
				{
					if (!ifa->ifa_addr || ifa->ifa_addr->sa_family != AF_INET)
						continue;

					InterfaceInfo info;
					info.name = ifa->ifa_name ? ifa->ifa_name : "";
					info.isUp = (ifa->ifa_flags & IFF_UP) != 0;
					info.isLoopback = (ifa->ifa_flags & IFF_LOOPBACK) != 0 || info.name == "lo";

					sockaddr_in* sin = (sockaddr_in*)ifa->ifa_addr;
					char buf[INET_ADDRSTRLEN] = {0};
					if (inet_ntop(AF_INET, &sin->sin_addr, buf, sizeof(buf)))
						info.ip = buf;

					if (ifa->ifa_netmask && ifa->ifa_netmask->sa_family == AF_INET)
					{
						sockaddr_in* msin = (sockaddr_in*)ifa->ifa_netmask;
						if (inet_ntop(AF_INET, &msin->sin_addr, buf, sizeof(buf)))
							info.netmask = buf;
					}

					if ((ifa->ifa_flags & IFF_BROADCAST) && ifa->ifa_broadaddr && ifa->ifa_broadaddr->sa_family == AF_INET)
					{
						sockaddr_in* bsin = (sockaddr_in*)ifa->ifa_broadaddr;
						if (inet_ntop(AF_INET, &bsin->sin_addr, buf, sizeof(buf)))
							info.broadcast = buf;
					}
					if (info.broadcast.empty() && !info.ip.empty() && !info.netmask.empty())
					{
						uint32_t ipInt = ntohl(sin->sin_addr.s_addr);
						sockaddr_in* msin = (sockaddr_in*)ifa->ifa_netmask;
						uint32_t maskInt = ntohl(msin->sin_addr.s_addr);
						uint32_t brdInt = ipInt | (~maskInt);
						in_addr brdAddr;
						brdAddr.s_addr = htonl(brdInt);
						if (inet_ntop(AF_INET, &brdAddr, buf, sizeof(buf)))
							info.broadcast = buf;
					}

					std::string lower = info.name;
					for (char& c : lower) c = (char)tolower((unsigned char)c);

					if (lower.find("rmnet") == 0 || lower.find("ccmni") == 0 || lower.find("pdp") == 0
					    || lower.find("wwan") == 0 || lower.find("clat") == 0 || lower.find("radio") == 0)
					{
						info.isCellular = true;
					}
					if (lower.find("tun") == 0 || lower.find("tap") == 0 || lower.find("wg") == 0 || lower.find("ppp") == 0)
					{
						info.isVpn = true;
					}
					if (lower.find("ap") == 0 || lower.find("softap") == 0 || lower.find("swlan") == 0 || lower.find("tether") == 0
					    || info.ip.find("192.168.43.") == 0 || info.ip.find("192.168.44.") == 0 || info.ip.find("192.168.49.") == 0)
					{
						info.isHotspot = true;
					}

					if (!info.ip.empty() && info.ip != "0.0.0.0")
						list.push_back(info);
				}
				dyn_freeifaddrs(ifap);
			}
		}
		else
		{
			int fd = socket(AF_INET, SOCK_DGRAM, 0);
			if (fd >= 0)
			{
				char buf[2048] = {0};
				struct ifconf ifc;
				ifc.ifc_len = sizeof(buf);
				ifc.ifc_buf = buf;
				if (ioctl(fd, SIOCGIFCONF, &ifc) == 0)
				{
					struct ifreq* it = ifc.ifc_req;
					const struct ifreq* const end = it + (ifc.ifc_len / sizeof(struct ifreq));
					for (; it != end; ++it)
					{
						InterfaceInfo info;
						info.name = it->ifr_name;
						sockaddr_in* sin = (sockaddr_in*)&it->ifr_addr;
						char ipBuf[INET_ADDRSTRLEN] = {0};
						if (inet_ntop(AF_INET, &sin->sin_addr, ipBuf, sizeof(ipBuf)))
							info.ip = ipBuf;

						struct ifreq ifr;
						memset(&ifr, 0, sizeof(ifr));
						strncpy(ifr.ifr_name, it->ifr_name, IFNAMSIZ - 1);
						if (ioctl(fd, SIOCGIFFLAGS, &ifr) == 0)
						{
							info.isUp = (ifr.ifr_flags & IFF_UP) != 0;
							info.isLoopback = (ifr.ifr_flags & IFF_LOOPBACK) != 0 || info.name == "lo";
						}
						if (ioctl(fd, SIOCGIFBRDADDR, &ifr) == 0)
						{
							sockaddr_in* bsin = (sockaddr_in*)&ifr.ifr_broadaddr;
							if (inet_ntop(AF_INET, &bsin->sin_addr, ipBuf, sizeof(ipBuf)))
								info.broadcast = ipBuf;
						}

						std::string lower = info.name;
						for (char& c : lower) c = (char)tolower((unsigned char)c);
						if (lower.find("rmnet") == 0 || lower.find("ccmni") == 0 || lower.find("pdp") == 0
						    || lower.find("wwan") == 0 || lower.find("clat") == 0 || lower.find("radio") == 0)
						{
							info.isCellular = true;
						}
						if (lower.find("tun") == 0 || lower.find("tap") == 0 || lower.find("wg") == 0 || lower.find("ppp") == 0)
						{
							info.isVpn = true;
						}
						if (lower.find("ap") == 0 || lower.find("softap") == 0 || lower.find("swlan") == 0 || lower.find("tether") == 0
						    || info.ip.find("192.168.43.") == 0 || info.ip.find("192.168.44.") == 0 || info.ip.find("192.168.49.") == 0)
						{
							info.isHotspot = true;
						}

						if (!info.ip.empty() && info.ip != "0.0.0.0")
							list.push_back(info);
					}
				}
				::close(fd);
			}
		}
#else
		// Windows: every adapter with its own subnet broadcast. 255.255.255.255
		// alone leaves through one adapter only, often a VPN's or a link-local
		// one, and the phone that opened the match never heard the search
		ULONG size = 16 * 1024;
		std::vector<unsigned char> buf(size);
		ULONG ret = ERROR_BUFFER_OVERFLOW;
		for (int tries = 0; tries < 3 && ret == ERROR_BUFFER_OVERFLOW; ++tries)
		{
			buf.resize(size);
			ret = GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
			                           nullptr, (IP_ADAPTER_ADDRESSES*)buf.data(), &size);
		}
		if (ret == NO_ERROR)
		{
			for (IP_ADAPTER_ADDRESSES* a = (IP_ADAPTER_ADDRESSES*)buf.data(); a; a = a->Next)
			{
				std::string name;
				if (a->FriendlyName)
				{
					char nb[256] = {0};
					WideCharToMultiByte(CP_UTF8, 0, a->FriendlyName, -1, nb, sizeof(nb) - 1, nullptr, nullptr);
					name = nb;
				}
				std::string desc;
				if (a->Description)
				{
					char db[256] = {0};
					WideCharToMultiByte(CP_UTF8, 0, a->Description, -1, db, sizeof(db) - 1, nullptr, nullptr);
					desc = db;
				}
				std::string lower = name + " " + desc;
				for (char& c : lower) c = (char)tolower((unsigned char)c);
				for (IP_ADAPTER_UNICAST_ADDRESS* u = a->FirstUnicastAddress; u; u = u->Next)
				{
					if (!u->Address.lpSockaddr || u->Address.lpSockaddr->sa_family != AF_INET)
						continue;
					const sockaddr_in* sin = (const sockaddr_in*)u->Address.lpSockaddr;
					const uint32_t ipInt = ntohl(sin->sin_addr.s_addr);
					if ((ipInt >> 16) == 0xA9FE)
						continue;   // 169.254.x.x: an adapter with no network
					InterfaceInfo info;
					info.name = name;
					info.isUp = a->OperStatus == IfOperStatusUp;
					info.isLoopback = a->IfType == IF_TYPE_SOFTWARE_LOOPBACK;
					info.isVpn = a->IfType == IF_TYPE_TUNNEL || a->IfType == IF_TYPE_PPP || lower.find("vpn") != std::string::npos
					          || lower.find("tap-") != std::string::npos || lower.find("wireguard") != std::string::npos
					          || lower.find("tailscale") != std::string::npos || lower.find("zerotier") != std::string::npos
					          || lower.find("hyper-v") != std::string::npos || lower.find("virtualbox") != std::string::npos
					          || lower.find("vmware") != std::string::npos || lower.find("wsl") != std::string::npos;
					char tb[INET_ADDRSTRLEN] = {0};
					in_addr ad;
					ad.s_addr = sin->sin_addr.s_addr;
					if (inet_ntop(AF_INET, &ad, tb, sizeof(tb)))
						info.ip = tb;
					const unsigned prefix = std::min<unsigned>(32, u->OnLinkPrefixLength);
					const uint32_t mask = prefix == 0 ? 0u : 0xFFFFFFFFu << (32 - prefix);
					ad.s_addr = htonl(mask);
					if (inet_ntop(AF_INET, &ad, tb, sizeof(tb)))
						info.netmask = tb;
					ad.s_addr = htonl(ipInt | ~mask);
					if (prefix > 0 && prefix < 31 && inet_ntop(AF_INET, &ad, tb, sizeof(tb)))
						info.broadcast = tb;
					if (!info.ip.empty() && info.ip != "0.0.0.0")
						list.push_back(info);
				}
			}
		}
#endif
		return list;
	}

	/// the address of this phone in the local network: the one a UDP socket
	/// "towards" the internet gets (connect sends nothing), "" if none
	std::string networkAddress()
	{
		std::string out;
		const int fd = (int)socket(AF_INET, SOCK_DGRAM, 0);
		if (fd < 0)
			return out;
		sockaddr_in to{};
		to.sin_family = AF_INET;
		to.sin_port = htons(53);
		to.sin_addr.s_addr = htonl(0x08080808);   // 8.8.8.8
		if (connect(fd, (sockaddr*)&to, sizeof(to)) == 0)
		{
			sockaddr_in me{};
			socklen_t len = sizeof(me);
			if (getsockname(fd, (sockaddr*)&me, &len) == 0 && me.sin_addr.s_addr != 0)
			{
				char buf[64] = {0};
				if (inet_ntop(AF_INET, &me.sin_addr, buf, sizeof(buf)))
					out = buf;
			}
		}
#if defined(_WIN32)
		closesocket(fd);
#else
		::close(fd);
#endif
		return out;
	}

#if !defined(_WIN32)
	std::vector<std::string> getArpNeighbors(const std::string& ifname)
	{
		std::vector<std::string> ips;
		std::ifstream file("/proc/net/arp");
		if (!file.is_open())
			return ips;

		std::string line;
		std::getline(file, line); // header
		while (std::getline(file, line))
		{
			std::istringstream iss(line);
			std::string ip, hwType, flags, mac, mask, dev;
			if (iss >> ip >> hwType >> flags >> mac >> mask >> dev)
			{
				if ((ifname.empty() || dev == ifname) && ip != "0.0.0.0" && flags != "0x0")
				{
					ips.push_back(ip);
				}
			}
		}
		return ips;
	}

	std::string getDefaultGatewayForInterface(const std::string& ifname)
	{
		std::ifstream file("/proc/net/route");
		if (!file.is_open())
			return "";

		std::string line;
		std::getline(file, line); // header
		while (std::getline(file, line))
		{
			std::istringstream iss(line);
			std::string dev, dest, gw;
			if (iss >> dev >> dest >> gw)
			{
				if (dev == ifname && dest == "00000000" && gw != "00000000")
				{
					unsigned int gwh = 0;
					std::stringstream ss;
					ss << std::hex << gw;
					ss >> gwh;
					in_addr addr;
					addr.s_addr = gwh;
					char buf[INET_ADDRSTRLEN] = {0};
					if (inet_ntop(AF_INET, &addr, buf, sizeof(buf)))
						return buf;
				}
			}
		}
		return "";
	}
#endif

	std::string sSelectedInterface;

	std::string bestLocalAddress()
	{
		auto interfaces = getNetworkInterfaces();
		if (!sSelectedInterface.empty())
		{
			for (const auto& ifa : interfaces)
			{
				if (ifa.name == sSelectedInterface && !ifa.ip.empty() && ifa.ip != "0.0.0.0")
					return ifa.ip;
			}
		}

#if defined(_WIN32)
		// Windows: the address of the route out (its adapters' names say
		// nothing of what they are; a PC on cable and Wi-Fi has two)
		const std::string routed = networkAddress();
		if (!routed.empty())
			return routed;
#endif
		std::string bestHotspot;
		std::string bestWifi;
		std::string bestEthernet;
		std::string bestOther;

		for (const auto& ifa : interfaces)
		{
			if (!ifa.isUp || ifa.isLoopback || ifa.isCellular || ifa.isVpn)
				continue;

			if (ifa.isHotspot && bestHotspot.empty())
				bestHotspot = ifa.ip;
			else if ((ifa.name.find("wlan") != std::string::npos || ifa.name.find("wifi") != std::string::npos) && bestWifi.empty())
				bestWifi = ifa.ip;
			else if ((ifa.name.find("eth") != std::string::npos || ifa.name.find("rndis") != std::string::npos) && bestEthernet.empty())
				bestEthernet = ifa.ip;
			else if (bestOther.empty())
				bestOther = ifa.ip;
		}

		if (!bestHotspot.empty()) return bestHotspot;
		if (!bestWifi.empty()) return bestWifi;
		if (!bestEthernet.empty()) return bestEthernet;
		if (!bestOther.empty()) return bestOther;

		return networkAddress();
	}
}

// ---------------------------------------------------------------------------
//  the log
// ---------------------------------------------------------------------------

namespace
{
	std::vector<std::string>& logLines()
	{
		static std::vector<std::string> lines;
		return lines;
	}
	constexpr std::size_t LOG_MAX = 6000;
	const char* LOG_FILE = "lan_log.txt";
}

#if defined(__ANDROID__)
#include <android/log.h>
#endif

namespace LanLog
{
	void write(const std::string& line)
	{
		const unsigned t = SDL_GetTicks();
		char stamp[24];
		std::snprintf(stamp, sizeof(stamp), "[%6u.%03u] ", t / 1000, t % 1000);
		std::vector<std::string>& lines = logLines();
		if (lines.size() >= LOG_MAX)
			lines.erase(lines.begin(), lines.begin() + LOG_MAX / 4);
		lines.push_back(stamp + line);
		if (LanTrace::active())
		{
			std::string t = line;
			std::replace(t.begin(), t.end(), ',', ';');
			LanTrace::row('L', t);
		}
		std::cerr << "LAN " << stamp << line << std::endl;
#if defined(__ANDROID__)
		__android_log_print(ANDROID_LOG_INFO, "BlobbyLAN", "%s%s", stamp, line.c_str());
#endif
	}

	std::string report()
	{
		std::ostringstream o;
		o << "Blobby Volley 3 " << BLOBBY3_VERSION << " - LAN report\n";
		o << "platform: " << SDL_GetPlatform() << ", cpus " << SDL_GetCPUCount() << ", ram " << SDL_GetSystemRAM() << " MB\n";
		try
		{
			UserConfig config;
			config.loadFile("config.xml");
			o << "network_side " << config.getInteger("network_side") << ", gamefps " << config.getInteger("gamefps")
			  << ", touch_type " << config.getInteger("blobby_touch_type") << ", max_fps " << config.getInteger("max_fps")
			  << "\nlan: " << LanSettings::fromConfig(config).rules << ", points " << config.getInteger("lan_points", 15)
			  << ", fps " << config.getInteger("lan_gamefps", 75) << ", powers " << config.getBool("lan_abilities", true)
			  << ", serve " << config.getBool("lan_serve", false) << ", tempo " << config.getBool("lan_tempo", false)
			  << ", toss " << config.getBool("lan_coin_toss", true) << "\n";
		}
		catch (...)
		{
		}
		const std::vector<std::string>& lines = logLines();
		if (lines.empty())
		{
			// nothing in this run: the last session saved before
			try
			{
				FileRead file(LOG_FILE);
				const std::vector<char> raw = file.readRawBytes(file.length());
				o << "(saved log of an earlier run)\n" << std::string(raw.begin(), raw.end());
			}
			catch (...)
			{
				o << "(no log)\n";
			}
			return o.str();
		}
		for (const std::string& line : lines)
			o << line << "\n";
		return o.str();
	}

	void save()
	{
		try
		{
			std::string text;
			for (const std::string& line : logLines())
				text += line + "\n";
			FileWrite file(LOG_FILE);
			file.write(text.data(), text.size());
			file.close();
		}
		catch (const std::exception& e)
		{
			std::cerr << "LAN: cannot save the log: " << e.what() << std::endl;
		}
	}
}

// ---------------------------------------------------------------------------
//  player
// ---------------------------------------------------------------------------

LanPlayer LanPlayer::fromConfig(const IUserConfigReader& config)
{
	const int side = config.getInteger("network_side") == RIGHT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
	const std::string prefix = side == LEFT_PLAYER ? "left" : "right";
	LanPlayer p;
	p.name = config.getString(prefix + "_player_name");
	p.color = Color(config.getInteger(prefix + "_blobby_color_r"), config.getInteger(prefix + "_blobby_color_g"),
	                config.getInteger(prefix + "_blobby_color_b")).toInt();
	p.oscillate = config.getBool(prefix + "_blobby_oscillate") && Story::completed();   // a reward of the story
	p.parts = BlobParts::fromConfig(config, side);
	p.glow = Story::glowOn(config, side);
	p.aura = Story::auraOn(config, side);
	p.darkAura = Story::darkAuraOn(config, side);
	return p;
}

// ---------------------------------------------------------------------------
//  one step
// ---------------------------------------------------------------------------

PlayerInputAbs LanSession::Step::input() const
{
	return PlayerInputAbs(flags, target, power);
}

LanSession::Step LanSession::Step::from(const PlayerInputAbs& in, uint8_t power)
{
	Step step;
	step.flags = in.getFlags();
	step.target = in.getTarget();
	step.power = power ? power : in.getPower();
	return step;
}

// ---------------------------------------------------------------------------
//  the session
// ---------------------------------------------------------------------------

namespace
{
	/// the open sessions: Android keeps the Wi-Fi out of power save while any is open
	int gLanWifiUsers = 0;
	void lanWifi(bool on)
	{
		gLanWifiUsers += on ? 1 : -1;
		if (gLanWifiUsers < 0)
			gLanWifiUsers = 0;
#if defined(__ANDROID__)
		if (on ? gLanWifiUsers != 1 : gLanWifiUsers != 0)
			return;
		JNIEnv* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
		jobject activity = static_cast<jobject>(SDL_AndroidGetActivity());
		if (!env || !activity)
			return;
		jclass cls = env->GetObjectClass(activity);
		jmethodID mid = cls ? env->GetMethodID(cls, "setLanWifi", "(Z)Z") : nullptr;
		bool ok = false;
		if (mid)
			ok = env->CallBooleanMethod(activity, mid, (jboolean)on);
		if (env->ExceptionCheck())
		{
			env->ExceptionClear();
			ok = false;
		}
		LanLog::log("wifi low latency ", on ? "on" : "off", ok ? "" : " (failed)");
		if (cls)
			env->DeleteLocalRef(cls);
		env->DeleteLocalRef(activity);
#endif
	}
}

LanSession::~LanSession()
{
	LanTrace::end();
	if (mWifiHeld)
		lanWifi(false);
	if (mServer)
		mServer->Disconnect(50);
	if (mClient)
		mClient->Disconnect(50);
}

void LanSession::setSelectedInterface(const std::string& name)
{
	sSelectedInterface = name;
	LanLog::log("interface selected: ", name.empty() ? "(auto)" : name);
}

std::string LanSession::selectedInterface()
{
	return sSelectedInterface;
}

std::vector<LanInterfaceChoice> LanSession::availableInterfaces()
{
	std::vector<LanInterfaceChoice> choices;
	std::string autoIp = bestLocalAddress();
	std::string autoLabel = autoIp.empty() ? "Auto" : ("Auto (" + autoIp + ")");
	choices.push_back({"", autoLabel, autoIp});

	auto ifaces = getNetworkInterfaces();

	auto priority = [](const InterfaceInfo& info) {
		if (info.isHotspot) return 0;
		if (info.name.find("wlan") != std::string::npos || info.name.find("wifi") != std::string::npos) return 1;
		if (info.name.find("eth") != std::string::npos || info.name.find("rndis") != std::string::npos) return 2;
		if (info.isVpn) return 3;
		if (info.isCellular) return 4;
		return 5;
	};

	std::stable_sort(ifaces.begin(), ifaces.end(), [&](const InterfaceInfo& a, const InterfaceInfo& b) {
		return priority(a) < priority(b);
	});

	for (const auto& ifa : ifaces)
	{
		if (ifa.isLoopback || ifa.ip.empty() || ifa.ip == "0.0.0.0")
			continue;

		std::string label = ifa.name + " (" + ifa.ip + ")";
		choices.push_back({ifa.name, label, ifa.ip});
	}

	return choices;
}

std::shared_ptr<LanSession>& LanSession::current()
{
	static std::shared_ptr<LanSession> session;
	return session;
}

std::shared_ptr<LanSession> LanSession::host(const LanSettings& settings, const LanPlayer& me)
{
	std::shared_ptr<LanSession> s(new LanSession);
	s->mWifiHeld = true;
	lanWifi(true);
	s->mRole = Role::HOST;
	LanTrace::begin("host");
	s->mSettings = settings;
	s->mMe = me;
	s->mServer.reset(new RakServer);
	// a few connections: a half open one of a failed attempt must not block
	// the next attempt; the guest is the one that says hello
	if (!s->mServer->Start(8, RAKNET_THREAD_SLEEP_TIME, PORT))
	{
		LanLog::log("host: cannot open port ", PORT);
		return nullptr;
	}
	s->mStatus = Status::WAITING;

	// advertise match metadata to LanFinder pings
	RakNet::BitStream bs;
	bs.Write("BV3", 3);
	bs.Write((const char*)me.name.c_str(), (int)me.name.length() + 1);
	bs.Write((const char*)settings.rules.c_str(), (int)settings.rules.length() + 1);
	bs.Write((uint16_t)settings.points);
	bs.Write((uint8_t)(settings.abilities ? 1 : 0));
	bs.Write((uint8_t)(settings.serveBeta ? 1 : 0));
	bs.Write((uint8_t)(settings.tempo ? 1 : 0));
	bs.Write((uint16_t)settings.gameFps);
	s->mServer->SetOfflinePingResponse((const char*)bs.GetData(), bs.GetNumberOfBytesUsed());

	LanLog::log("host: open on port ", PORT, ", address ", s->localAddress(), ", player ", me.name, ", rules ", settings.rules,
	            ", points ", settings.points, ", fps ", settings.gameFps, ", powers ", settings.abilities, " (cooldown ",
	            settings.cooldown, "%, draft ", settings.draft, "), serve ", settings.serveBeta, ", tempo ", settings.tempo,
	            ", toss ", settings.coinToss);
	return s;
}

std::shared_ptr<LanSession> LanSession::join(const std::string& address, const LanPlayer& me)
{
	std::shared_ptr<LanSession> s(new LanSession);
	s->mWifiHeld = true;
	lanWifi(true);
	s->mRole = Role::GUEST;
	LanTrace::begin("guest");
	s->mMe = me;
	std::string ip = address;
	int port = PORT;
	const std::size_t colon = address.find(':');
	if (colon != std::string::npos)
	{
		ip = address.substr(0, colon);
		port = std::atoi(address.c_str() + colon + 1);
		if (port <= 0 || port > 65535)
			port = PORT;
	}
	s->mHostIp = ip;
	s->mHostPort = (unsigned short)port;
	s->mClient.reset(new RakClient);
	s->mStatus = Status::CONNECTING;
	s->mConnectStart = std::max(1u, (unsigned)SDL_GetTicks());
	LanLog::log("guest: joining ", ip, ":", port, " as ", me.name);
	s->connect();
	return s;
}

void LanSession::connect()
{
	++mAttempts;
	LanLog::log("guest: connection attempt ", mAttempts);
	if (mHostIp.empty() || !mClient->Connect(mHostIp.c_str(), mHostPort, 0, 0, RAKNET_THREAD_SLEEP_TIME))
	{
		LanLog::log("guest: Connect() refused at once");
		fail("cannot reach the host");
	}
}

void LanSession::fail(const std::string& error)
{
	if (mStatus == Status::CLOSED)
		return;
	mStatus = Status::CLOSED;
	mError = error;
	LanLog::log("closed: ", error, " (steps in ", mPacketsIn, ", out ", mPacketsOut, ", rtt ", roundTrip(), " ms)");
	LanLog::save();
}

void LanSession::close()
{
	LanLog::log(mRole == Role::HOST ? "host" : "guest", ": leaving (status ", (int)mStatus, ")");
	if (mStatus == Status::READY)
	{
		const unsigned char id = ID_LAN_QUIT;
		send(&id, 1);
	}
	LanLog::save();
	LanTrace::end();
	if (mWifiHeld)
	{
		mWifiHeld = false;
		lanWifi(false);
	}
	mStatus = Status::CLOSED;
	if (mServer)
		mServer->Disconnect(100);
	if (mClient)
		mClient->Disconnect(100);
	mServer.reset();
	mClient.reset();
}

void LanSession::send(const void* data, int length)
{
	if (mServer && mHasPeer)
	{
		PlayerID peer;
		peer.binaryAddress = mPeerAddress;
		peer.port = mPeerPort;
		bool ok = mServer->Send((const char*)data, length, HIGH_PRIORITY, RELIABLE_ORDERED, 0, peer, false);
		if (!ok)
		{
			LanLog::log("host: send() to ", mServer->PlayerIDToDottedIP(peer), ":", peer.port, " failed, retrying via sendTo");
			sendTo(mPeerAddress, mPeerPort, data, length);
		}
	}
	else if (mClient)
		mClient->Send((const char*)data, length, HIGH_PRIORITY, RELIABLE_ORDERED, 0);
}

void LanSession::sendLoose(const void* data, int length)
{
	if (mServer && mHasPeer)
	{
		PlayerID peer;
		peer.binaryAddress = mPeerAddress;
		peer.port = mPeerPort;
		mServer->Send((const char*)data, length, HIGH_PRIORITY, UNRELIABLE, 1, peer, false);
	}
	else if (mClient)
		mClient->Send((const char*)data, length, HIGH_PRIORITY, UNRELIABLE, 1);
}

void LanSession::sendTo(unsigned int address, unsigned short port, const void* data, int length)
{
	if (!mServer)
		return;
	PlayerID to;
	to.binaryAddress = address;
	to.port = port;
	mServer->Send((const char*)data, length, HIGH_PRIORITY, RELIABLE_ORDERED, 0, to, false);
}

void LanSession::writeHello()
{
	RakNet::BitStream s;
	s.Write((unsigned char)ID_LAN_HELLO);
	s.Write(PROTOCOL);
	writeString(s, BLOBBY3_VERSION);
	writePlayer(s, mMe);
	send(s.GetData(), s.GetNumberOfBytesUsed());
}

void LanSession::writeWelcome()
{
	mLastWelcomeFlush = std::max(1u, (unsigned)SDL_GetTicks());
	RakNet::BitStream w;
	w.Write((unsigned char)ID_LAN_WELCOME);
	writeSettings(w, mSettings);
	writePlayer(w, mMe);
	send(w.GetData(), w.GetNumberOfBytesUsed());
	// and out of the ordered channel too: a lost first welcome held every
	// repeat behind it until RakNet sent it again (seconds on a phone's
	// Wi-Fi, the guest waiting at the connection); a repeat is ignored
	sendLoose(w.GetData(), w.GetNumberOfBytesUsed());
}

std::string LanSession::localAddress() const
{
	std::string ip = bestLocalAddress();
	if (ip.empty() && mServer)
		ip = mServer->GetLocalIP(0) ? mServer->GetLocalIP(0) : "";
	return ip;
}

int LanSession::ping() const
{
	if (mServer && mHasPeer)
	{
		PlayerID peer;
		peer.binaryAddress = mPeerAddress;
		peer.port = mPeerPort;
		return mServer->GetLastPing(peer);
	}
	if (mClient)
		return mClient->GetLastPing();
	return -1;
}

void LanSession::poll()
{
	for (int guard = 0; guard < 500; ++guard)
	{
		packet_ptr packet = mServer ? mServer->Receive() : mClient ? mClient->Receive() : packet_ptr();
		if (!packet)
			break;
		const unsigned char id = packet->data[0];
		const PlayerID from = packet->playerId;
		const bool fromPeer = mHasPeer && from.binaryAddress == mPeerAddress && from.port == mPeerPort;
		const std::string who = std::string(mServer ? mServer->PlayerIDToDottedIP(from) : mClient->PlayerIDToDottedIP(from))
		                      + ":" + std::to_string(from.port);
		switch (id)
		{
		case ID_NEW_INCOMING_CONNECTION:
			// the guest is the one that says hello (that may even come first)
			LanLog::log("host: connection from ", who);
			break;
		case ID_CONNECTION_REQUEST_ACCEPTED:
			LanLog::log("guest: connected to ", who, ", saying hello");
			mHasPeer = true;
			mPeerAddress = from.binaryAddress;
			mPeerPort = from.port;
			writeHello();
			mLastHello = std::max(1u, (unsigned)SDL_GetTicks());
			break;
		case ID_CONNECTION_ATTEMPT_FAILED:
			LanLog::log("guest: attempt ", mAttempts, " failed");
			if (mClient && mStatus == Status::CONNECTING && mAttempts < 4)
				connect();   // Wi-Fi may drop the first packets: again
			else
				fail("cannot reach the host");
			break;
		case ID_NO_FREE_INCOMING_CONNECTIONS:
			LanLog::log("guest: the host has no free connection");
			fail("the host is already playing");
			break;
		case ID_DISCONNECTION_NOTIFICATION:
		case ID_CONNECTION_LOST:
			LanLog::log(id == ID_CONNECTION_LOST ? "connection lost: " : "disconnected: ", who, fromPeer ? " (the opponent)" : "");
			if (!fromPeer)
				break;   // a stale attempt, ping probe, or unrelated peer, not our active opponent
			if (mServer && mStatus == Status::WAITING)
			{
				// the guest went away before the match: wait for another one
				mHasPeer = false;
				break;
			}
			fail(id == ID_CONNECTION_LOST ? "connection lost" : "the opponent left the match");
			break;
		default:
			if (mServer && id == ID_LAN_HELLO && !fromPeer)
			{
				if (mStatus == Status::READY)
				{
					// If the match is actively simulating steps, refuse external joiners
					if (mMatchStarted || (!mOwnSteps.empty() && (int)mOwnSteps.size() > PREFILL))
					{
						LanLog::log("host: hello from ", who, " while playing: refused");
						RakNet::BitStream r;
						r.Write((unsigned char)ID_LAN_REJECT);
						writeString(r, "the host is already playing");
						sendTo(from.binaryAddress, from.port, r.GetData(), r.GetNumberOfBytesUsed());
						break;
					}
					LanLog::log("host: guest reconnected from ", who, " before match kickoff, re-accepting");
				}
				// the guest (a newer attempt replaces an older one)
				if (mHasPeer && (mPeerAddress != from.binaryAddress || mPeerPort != from.port))
				{
					PlayerID old;
					old.binaryAddress = mPeerAddress;
					old.port = mPeerPort;
					mServer->Kick(old);
				}
				mHasPeer = true;
				mPeerAddress = from.binaryAddress;
				mPeerPort = from.port;
				LanLog::log("host: guest is ", who);
			}
			else if (mServer && !fromPeer)
				break;   // not our guest
			handle(packet->data, packet->length);
			break;
		}
	}
	if (mClient && mStatus == Status::CONNECTING)
	{
		const unsigned now = SDL_GetTicks();
		// the hello again until the host answers
		if (mHasPeer && now - mLastHello > 300)
		{
			LanLog::log("guest: no welcome yet, hello again");
			writeHello();
			mLastHello = std::max(1u, now);
		}
		if (now - mConnectStart > 15000)
			fail("no answer from the host");
	}
	repeatPreMatch();
	if (mOwnTossAt && mHasPeer)
	{
		const unsigned now = SDL_GetTicks();
		if (now - mOwnTossAt > 8000)
			mOwnTossAt = 0;
		else if (now - mOwnTossLast >= 400)
		{
			mOwnTossLast = std::max(1u, now);
			RakNet::BitStream s;
			s.Write((unsigned char)ID_LAN_TOSS);
			s.Write(mOwnTossCall);
			s.Write(mOwnTossFace);
			sendLoose(s.GetData(), s.GetNumberOfBytesUsed());
		}
	}
	traceStats();
	releaseJitter();
	if (mServer && mStatus == Status::READY && !mMatchStarted && mRemotePick < 0 && mHasPeer && mLastWelcomeFlush == 0)
	{
		writeWelcome();
	}
}

void LanSession::handle(const unsigned char* data, unsigned length)
{
	RakNet::BitStream s(const_cast<unsigned char*>(data), length, false);
	unsigned char id = 0;
	s.Read(id);
	switch (id)
	{
	case ID_LAN_HELLO:
	{
		if (!mServer)
			break;
		int protocol = 0;
		std::string version;
		LanPlayer guest;
		const bool ok = s.Read(protocol) && readString(s, version) && readPlayer(s, guest);
		if (!ok || protocol != PROTOCOL || version != BLOBBY3_VERSION)
		{
			RakNet::BitStream r;
			r.Write((unsigned char)ID_LAN_REJECT);
			writeString(r, std::string("the host plays version ") + BLOBBY3_VERSION);
			send(r.GetData(), r.GetNumberOfBytesUsed());
			LanLog::log("host: guest with version ", version, " protocol ", protocol, " refused");
			break;
		}
		if (mStatus == Status::READY)
		{
			writeWelcome();   // a repeated hello: the welcome got lost or was late (or said again before the start)
			break;
		}
		mRemote = guest;
		resetMatch();
		writeWelcome();
		mStatus = Status::READY;
		LanLog::log("host: welcome sent to ", guest.name, ", match ", (int)mMatchId);
		break;
	}
	case ID_LAN_WELCOME:
	{
		if (!mClient || mStatus == Status::READY)
			break;   // (a repeat)
		LanSettings settings;
		LanPlayer host;
		if (!readSettings(s, settings) || !readPlayer(s, host))
		{
			fail("the host sent something strange");
			break;
		}
		if (!LanSettings::rulesAllowed(settings.rules))
			settings.rules = "default.lua";
		mSettings = settings;
		mRemote = host;
		resetMatch();
		mStatus = Status::READY;
		LanLog::log("guest: welcome from ", host.name, ": rules ", settings.rules, ", points ", settings.points, ", fps ",
		            settings.gameFps, ", powers ", settings.abilities, ", serve ", settings.serveBeta, ", tempo ", settings.tempo,
		            ", toss ", settings.coinToss);
		break;
	}
	case ID_LAN_REJECT:
	{
		std::string why;
		readString(s, why);
		LanLog::log("guest: refused: ", why);
		fail(why.empty() ? "the host refused" : why);
		break;
	}
	case ID_LAN_PICK:
	{
		int ability = -1;
		if (s.Read(ability))
			mRemotePick = ability;
		LanLog::log("the opponent chose power ", ability);
		// the host started already: the guest did not get the start, again
		if (mServer && mMatchStarted && mStartPicks[0] >= 0)
		{
			LanLog::log("host: a pick after the start, the start again");
			sendStart(mStartPicks[0], mStartPicks[1]);
			// and out of the ordered channel too: the first start may be the
			// message it waits for
			RakNet::BitStream r;
			r.Write((unsigned char)ID_LAN_START);
			r.Write(mStartPicks[0]);
			r.Write(mStartPicks[1]);
			sendLoose(r.GetData(), r.GetNumberOfBytesUsed());
		}
		break;
	}
	case ID_LAN_START:
	{
		int hostPick = -1, guestPick = -1;
		if (s.Read(hostPick) && s.Read(guestPick))
		{
			// Host is LEFT_PLAYER, Guest is RIGHT_PLAYER
			mRemotePick = (mRole == Role::GUEST) ? hostPick : guestPick;
		}
		mMatchStarted = true;
		LanLog::log("received match start from host (host pick ", hostPick, ", guest pick ", guestPick, ")");
		break;
	}
	case ID_LAN_TOSS:
	{
		unsigned char call = 0, face = 0;
		if (s.Read(call) && s.Read(face))
		{
			if (mToss)
				break;   // a repeat
			mToss = true;
			mTossCall = call & 1;
			mTossFace = face & 1;
			LanLog::log("coin toss: call ", (int)mTossCall, ", face ", (int)mTossFace);
		}
		break;
	}
	case ID_LAN_STEPS:
		handleSteps(s);
		break;
	case ID_LAN_CLIENT_INPUT:
	{
		unsigned char matchId = 0;
		unsigned int inputSeq = 0, sentTime = 0;
		unsigned char flags = 0, power = 0, powerSeq = 0;
		short target = -1;
		if (!s.Read(matchId) || !s.Read(inputSeq) || !s.Read(flags) ||
		    !s.Read(target) || !s.Read(power) || !s.Read(powerSeq) || !s.Read(sentTime))
			break;
		if (matchId != mMatchId)
			break;
		++mPacketsIn;
		if (inputSeq >= mLatestRemoteInputSeq)
		{
			mLatestRemoteInputSeq = inputSeq;
			mLatestRemoteStep.flags = flags;
			mLatestRemoteStep.target = target;
			mLatestRemoteStep.power = power;
			mLatestRemotePowerSeq = powerSeq;
			mHasRemoteInput = true;
		}
		const unsigned now = SDL_GetTicks();
		if (sentTime >= mEchoTime)
		{
			mEchoTime = sentTime;
			mEchoReceived = std::max(1u, now);
		}
		if (LanTrace::active())
		{
			// I,seq,seq_gap,gap_ms,guest_clock,flags,power
			const double t = LanTrace::now();
			LanTrace::rowf('I', "%u,%d,%.2f,%u,%u,%u", inputSeq, mTraceInputSeq ? (int)(inputSeq - mTraceInputSeq) : 0,
			               mTraceInputAt < 0 ? 0.0 : t - mTraceInputAt, sentTime, (unsigned)flags, (unsigned)power);
			mTraceInputAt = t;
			mTraceInputSeq = inputSeq;
		}
		break;
	}
	case ID_LAN_SNAPSHOT:
	{
		unsigned char matchId = 0;
		int step = 0;
		unsigned int echo = 0;
		unsigned short hold = 0;
		if (!s.Read(matchId) || !s.Read(step) || !s.Read(echo) || !s.Read(hold))
			break;
		if (matchId != mMatchId)
			break;
		++mPacketsIn;

		const unsigned now = SDL_GetTicks();
		if (echo)
		{
			const float rtt = std::max(0.f, float(int(now - echo) - int(hold)));
			if (rtt < 5000.f)
			{
				mRtt = mRtt < 0 ? rtt : mRtt * 0.9f + rtt * 0.1f;
				mRttPeak = std::max(rtt, mRttPeak < 0 ? rtt : mRttPeak * 0.995f);
			}
		}

		Snapshot snap;
		snap.step = step;

		std::shared_ptr<GenericIn> in = createGenericReader(&s);
		in->generic<DuelMatchState>(snap.state);
		unsigned char setsWon[2] = {0, 0};
		s.Read(setsWon[0]);
		s.Read(setsWon[1]);
		snap.sets[0] = setsWon[0];
		snap.sets[1] = setsWon[1];

		unsigned char eventCount = 0;
		if (s.Read(eventCount))
		{
			for (int i = 0; i < eventCount; ++i)
			{
				unsigned char age = 0, ev = 0, side = 0;
				float intensity = 0.f;
				if (s.Read(age) && s.Read(ev) && s.Read(side) && s.Read(intensity))
				{
					// an event already taken with an earlier snapshot: not again
					if (step - age > mLastEventStep)
						snap.events.emplace_back((MatchEvent::EventType)ev, (PlayerSide)side, intensity);
				}
			}
		}

#ifdef BLOBBY_CHEATS
		if (mJitterMs < 0.f)
		{
			mJitterMs = 0.f;
			if (const char* j = std::getenv("BV_LANJITTER"))
			{
				std::sscanf(j, "%f,%f,%f,%f", &mJitterMs, &mJitterStallRate, &mJitterStallMax, &mJitterLoss);
				LanLog::log("test: snapshot jitter ", mJitterMs, " ms, stalls ", mJitterStallRate, "/s up to ", mJitterStallMax,
				            " ms, loss ", mJitterLoss);
			}
		}
		if (mJitterLoss > 0.f && (double)std::rand() / RAND_MAX < mJitterLoss)
			break;   // lost on the way (the guest never sees it)
#endif
		mLastEventStep = std::max(mLastEventStep, step);
#ifdef BLOBBY_CHEATS
		if (mJitterMs > 0.f || mJitterStallRate > 0.f)
		{
			const double now = (double)SDL_GetPerformanceCounter() * 1000.0 / (double)SDL_GetPerformanceFrequency();
			const double dtSec = mJitterLastAt > 0.0 ? (now - mJitterLastAt) / 1000.0 : 0.0;
			mJitterLastAt = now;
			if (now >= mJitterStallEnd && (double)std::rand() / RAND_MAX < mJitterStallRate * dtSec)
				mJitterStallEnd = now + 20.0 + (double)std::rand() / RAND_MAX * std::max(0.f, mJitterStallMax - 20.f);
			double at = now + (double)std::rand() / RAND_MAX * mJitterMs;
			if (at < mJitterStallEnd)
				at = mJitterStallEnd;
			if (!mJitterHold.empty() && at < mJitterHold.back().at)
				at = mJitterHold.back().at;   // Wi-Fi keeps the order
			mJitterHold.push_back(HeldSnapshot{at, std::move(snap), length});
			break;
		}
#endif
		deliverSnapshot(std::move(snap), length);
		break;
	}
	case ID_LAN_PAUSE:
	{
		bool paused = false;
		if (s.Read(paused))
			mPauses.push_back(paused);
		LanLog::log("the opponent ", paused ? "paused" : "resumed");
		break;
	}
	case ID_LAN_MATCH_INFO:
	{
		unsigned char matchId = 0, count = 0;
		int timeMs = 0;
		if (!mClient || !s.Read(matchId) || matchId != mMatchId || !s.Read(timeMs) || !s.Read(count))
			break;
		std::vector<int> stats;
		for (int i = 0; i < count; ++i)
		{
			unsigned short v = 0;
			if (!s.Read(v))
				return;
			stats.push_back(v);
		}
		mMatchInfoTime = timeMs;
		mMatchInfoStats.swap(stats);
		mMatchInfoNew = true;
		break;
	}
	case ID_LAN_PAUSE_ASK:
	{
		bool ask = false;
		if (s.Read(ask))
			mPauseAsks.push_back(ask);
		LanLog::log("the opponent ", ask ? "asks for a pause" : "withdrew / declined the pause");
		break;
	}
	case ID_LAN_HASH:
	{
		int step = 0;
		unsigned int hash = 0;
		if (!s.Read(step) || !s.Read(hash))
			break;
		auto own = std::find_if(mOwnHashes.begin(), mOwnHashes.end(), [step](const std::pair<int, uint32_t>& h) { return h.first == step; });
		if (own != mOwnHashes.end())
		{
			if (own->second != hash && mDesyncStep < 0)
			{
				mDesyncStep = step;
				LanLog::log("OUT OF SYNC at step ", step, ": host hash ", hash, ", guest hash ", own->second,
				            " (rtt ", roundTrip(), " peak ", roundTripPeak(), ")");
			}
			mOwnHashes.erase(mOwnHashes.begin(), own + 1);
		}
		else
			mHostHashes.emplace_back(step, hash);
		break;
	}
	case ID_LAN_QUIT:
		LanLog::log("the opponent left");
		fail("the opponent left the match");
		break;
	case ID_LAN_REMATCH:
		LanLog::log("the opponent wants a rematch");
		mRematchRemote = true;
		if (mRematchLocal)
		{
			// both want it: the next messages already belong to the new match
			resetMatch();
			mRematchGo = true;
		}
		break;
	case ID_LAN_CHAT:
	{
		unsigned char kind = 0;
		ChatLine line;
		if (!s.Read(kind) || !readString(s, line.text) || kind > (unsigned char)Chat::READY)
			break;
		line.kind = (Chat)kind;
		if (line.kind == Chat::READY)
		{
			if (!mRemoteReady)   // (said again until the match starts: logged once)
				LanLog::log("the opponent is ready", line.text == "off" ? " (chat off)" : "");
			mRemoteReady = true;
			mRemoteChatOff = line.text == "off";
			break;
		}
		// one short line: printable ascii and whole utf-8 sequences only (the
		// font reads the bytes after a lead byte)
		std::string clean;
		const std::string& t = line.text;
		for (std::size_t i = 0; i < t.size() && clean.size() < CHAT_MAX; )
		{
			const unsigned char c = t[i];
			const std::size_t n = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
			bool ok = n > 0 && i + n <= t.size() && (n > 1 || (c >= 0x20 && c != 0x7f));
			for (std::size_t k = 1; ok && k < n; ++k)
				ok = ((unsigned char)t[i + k] & 0xC0) == 0x80;
			if (ok)
				clean.append(t, i, n);
			i += ok ? n : 1;
		}
		line.text = clean;
		line.ticks = SDL_GetTicks();
		mChat.push_back(std::move(line));
		if (mChat.size() > 32)
			mChat.pop_front();
		break;
	}
	default:
		break;   // unknown messages (a newer peer): ignored
	}
}

void LanSession::sendChat(Chat kind, const std::string& text)
{
	if (mStatus != Status::READY)
		return;
	if (kind == Chat::READY)
	{
		mOwnReady = true;
		mOwnReadyText = text;
	}
	RakNet::BitStream s;
	s.Write((unsigned char)ID_LAN_CHAT);
	s.Write((unsigned char)kind);
	writeString(s, text.substr(0, CHAT_MAX));
	send(s.GetData(), s.GetNumberOfBytesUsed());
}

bool LanSession::takeChat(ChatLine& out)
{
	if (mChat.empty())
		return false;
	out = std::move(mChat.front());
	mChat.pop_front();
	return true;
}

void LanSession::resetMatch()
{
	// the first PREFILL steps nobody moves: both phones send from PREFILL on
	mOwnSteps.assign(PREFILL, Step::from(PlayerInputAbs(), 0));
	mRemoteSteps.assign(PREFILL, Step::from(PlayerInputAbs(), 0));
	mPeerHas = PREFILL;
	mRemotePlayed = 0;
	++mMatchId;   // the same count on both phones: one reset per match
	mRemotePick = -1;
	mOwnPick = -1;
	mStartPicks[0] = mStartPicks[1] = -1;
	mMatchStarted = false;
	mToss = false;
	mOwnTossAt = mOwnTossLast = 0;
	mRecentEvents.clear();
	mLastEventStep = -1;
	mMatchInfoNew = false;
	mPauses.clear();
	mPauseAsks.clear();
	mHostHashes.clear();
	mOwnHashes.clear();
	mDesyncStep = -1;
	mRematchLocal = mRematchRemote = false;
	mSnapshotQueue.clear();
	mJitterHold.clear();
	mArrivals.clear();
	mLateness.clear();
	mBufferTarget = 2;

	mLatestRemoteStep = Step::from(PlayerInputAbs(), 0);
	mLatestRemoteInputSeq = 0;
	mLatestRemotePowerSeq = 0;
	mLastConsumedPowerSeq = 0;
	mHasRemoteInput = false;
	mOwnInputSeq = 0;
	mOwnPowerSeq = 0;
	mEchoTime = 0;
	mEchoReceived = 0;
}

void LanSession::flush(int played, bool force)
{
	if (mStatus != Status::READY)
		return;
	const unsigned now = SDL_GetTicks();
	if (!force && mLastFlush && now - mLastFlush < 6)
		return;   // a few ms apart is plenty (and the frame rate may be high)
	mLastFlush = now;
	const int first = std::max(PREFILL, mPeerHas);
	const int count = std::max(0, std::min((int)mOwnSteps.size() - first, MAX_STEPS_PER_PACKET));
	RakNet::BitStream s;
	s.Write((unsigned char)ID_LAN_STEPS);
	s.Write((unsigned char)mMatchId);
	s.Write(played);
	s.Write((int)mRemoteSteps.size());   // what arrived here: the other phone may forget it
	s.Write((unsigned int)now);
	// the other's send time back, with how long it waited here (round trip)
	s.Write((unsigned int)mEchoTime);
	s.Write((unsigned short)std::min<unsigned>(mEchoReceived ? now - mEchoReceived : 0, 60000));
	s.Write(first);
	s.Write((unsigned short)count);
	for (int i = 0; i < count; ++i)
	{
		const Step& step = mOwnSteps[first + i];
		s.Write((unsigned char)step.flags);
		s.Write((short)step.target);
		s.Write((unsigned char)step.power);
	}
	if (mServer && mHasPeer)
	{
		PlayerID peer;
		peer.binaryAddress = mPeerAddress;
		peer.port = mPeerPort;
		mServer->Send(&s, HIGH_PRIORITY, UNRELIABLE, 1, peer, false);
	}
	else if (mClient)
		mClient->Send(&s, HIGH_PRIORITY, UNRELIABLE, 1);
	++mPacketsOut;
}

void LanSession::handleSteps(RakNet::BitStream& s)
{
	unsigned char matchId = 0;
	int played = 0, has = 0, first = 0;
	unsigned int sent = 0, echo = 0;
	unsigned short hold = 0, count = 0;
	if (!s.Read(matchId) || !s.Read(played) || !s.Read(has) || !s.Read(sent) || !s.Read(echo) || !s.Read(hold)
	    || !s.Read(first) || !s.Read(count))
		return;
	if (matchId != mMatchId)
		return;   // the previous match (a rematch), or the next one before this phone is there
	++mPacketsIn;
	const unsigned now = SDL_GetTicks();
	mPeerHas = std::max(mPeerHas, std::min(has, (int)mOwnSteps.size()));
	// it cannot have played steps of ours it does not have (a stale count would
	// make this phone race to catch up)
	mRemotePlayed = std::max(mRemotePlayed, std::min(played, has));
	if (sent >= mEchoTime)
	{
		mEchoTime = sent;
		mEchoReceived = std::max(1u, now);
	}
	if (echo)
	{
		const float rtt = std::max(0.f, float(int(now - echo) - int(hold)));
		if (rtt < 5000.f)
		{
			mRtt = mRtt < 0 ? rtt : mRtt * 0.9f + rtt * 0.1f;
			// the worst recent round trip, slowly forgotten: the jitter of Wi-Fi
			mRttPeak = std::max(rtt, mRttPeak < 0 ? rtt : mRttPeak * 0.995f);
		}
	}
	for (int i = 0; i < count; ++i)
	{
		unsigned char f = 0, power = 0;
		short target = -1;
		if (!s.Read(f) || !s.Read(target) || !s.Read(power))
			break;
		const int index = first + i;
		if (index != (int)mRemoteSteps.size())
			continue;   // already here (a repeat), or after a gap (cannot be: sent from what arrived)
		Step step;
		step.flags = f;
		step.target = target;
		step.power = power;
		mRemoteSteps.push_back(step);
	}
}

int LanSession::delaySteps(float stepMs) const
{
	if (mRtt < 0 || stepMs <= 0.f)
		return 6;
	// half the worst recent round trip, plus a margin for the frame and the jitter
	const float oneWay = std::max(mRtt, mRttPeak) / 2.f + 12.f;
	return std::max(3, std::min(20, (int)std::ceil(oneWay / stepMs) + 1));
}

bool LanSession::remoteStep(int index, Step& out) const
{
	if (index < 0 || index >= (int)mRemoteSteps.size())
		return false;
	out = mRemoteSteps[index];
	return true;
}

void LanSession::sendPick(int ability)
{
	LanLog::log("own power ", ability);
	mOwnPick = ability;
	RakNet::BitStream s;
	s.Write((unsigned char)ID_LAN_PICK);
	s.Write(ability);
	send(s.GetData(), s.GetNumberOfBytesUsed());
}

void LanSession::repeatPreMatch()
{
	if (mStatus != Status::READY || mMatchStarted || !mHasPeer)
		return;
	const unsigned now = SDL_GetTicks();
	if (mLastRepeat && now - mLastRepeat < 700)
		return;
	mLastRepeat = std::max(1u, now);
	// unreliable: said again on the reliable ordered channel, these words wait
	// behind any message of it that got lost (the host then never saw the
	// guest's power, and both phones waited at the pick); each is the same
	// every time, and a lost one comes again in 700 ms
	// the guest: hello (the host takes this connection as the guest's, and
	// answers with a welcome the guest ignores now)
	if (mClient)
	{
		RakNet::BitStream s;
		s.Write((unsigned char)ID_LAN_HELLO);
		s.Write(PROTOCOL);
		writeString(s, BLOBBY3_VERSION);
		writePlayer(s, mMe);
		sendLoose(s.GetData(), s.GetNumberOfBytesUsed());
	}
	if (mOwnReady)
	{
		RakNet::BitStream s;
		s.Write((unsigned char)ID_LAN_CHAT);
		s.Write((unsigned char)Chat::READY);
		writeString(s, mOwnReadyText.substr(0, CHAT_MAX));
		sendLoose(s.GetData(), s.GetNumberOfBytesUsed());
	}
	if (mOwnPick >= 0)
	{
		RakNet::BitStream s;
		s.Write((unsigned char)ID_LAN_PICK);
		s.Write(mOwnPick);
		sendLoose(s.GetData(), s.GetNumberOfBytesUsed());
	}
}

void LanSession::sendStart(int hostPick, int guestPick)
{
	LanLog::log("host: sending match start (host pick ", hostPick, ", guest pick ", guestPick, ")");
	mMatchStarted = true;
	mStartPicks[0] = hostPick;
	mStartPicks[1] = guestPick;
	RakNet::BitStream s;
	s.Write((unsigned char)ID_LAN_START);
	s.Write(hostPick);
	s.Write(guestPick);
	send(s.GetData(), s.GetNumberOfBytesUsed());
}

void LanSession::sendToss(int call, int face)
{
	LanLog::log("own coin toss: call ", call, ", face ", face);
	RakNet::BitStream s;
	s.Write((unsigned char)ID_LAN_TOSS);
	s.Write((unsigned char)call);
	s.Write((unsigned char)face);
	send(s.GetData(), s.GetNumberOfBytesUsed());
	sendLoose(s.GetData(), s.GetNumberOfBytesUsed());
	mOwnTossCall = (unsigned char)call;
	mOwnTossFace = (unsigned char)face;
	mOwnTossAt = mOwnTossLast = std::max(1u, (unsigned)SDL_GetTicks());
}

bool LanSession::toss(int& call, int& face) const
{
	if (!mToss)
		return false;
	call = mTossCall;
	face = mTossFace;
	return true;
}

void LanSession::sendPause(bool paused)
{
	LanLog::log(paused ? "paused here" : "resumed here");
	RakNet::BitStream s;
	s.Write((unsigned char)ID_LAN_PAUSE);
	s.Write(paused);
	send(s.GetData(), s.GetNumberOfBytesUsed());
}

bool LanSession::takePause(bool& paused)
{
	if (mPauses.empty())
		return false;
	paused = mPauses.back();   // only the last one counts
	mPauses.clear();
	return true;
}

void LanSession::sendPauseAsk(bool ask)
{
	LanLog::log(ask ? "pause asked here" : "pause ask withdrawn / declined here");
	RakNet::BitStream s;
	s.Write((unsigned char)ID_LAN_PAUSE_ASK);
	s.Write(ask);
	send(s.GetData(), s.GetNumberOfBytesUsed());
}

bool LanSession::takePauseAsk(bool& ask)
{
	if (mPauseAsks.empty())
		return false;
	ask = mPauseAsks.back();
	mPauseAsks.clear();
	return true;
}

void LanSession::sendHash(int step, uint32_t hash)
{
	RakNet::BitStream s;
	s.Write((unsigned char)ID_LAN_HASH);
	s.Write(step);
	s.Write((unsigned int)hash);
	send(s.GetData(), s.GetNumberOfBytesUsed());
}

void LanSession::checkHash(int step, uint32_t hash)
{
	auto host = std::find_if(mHostHashes.begin(), mHostHashes.end(), [step](const std::pair<int, uint32_t>& h) { return h.first == step; });
	if (host != mHostHashes.end())
	{
		if (host->second != hash && mDesyncStep < 0)
		{
			mDesyncStep = step;
			LanLog::log("OUT OF SYNC at step ", step, ": host hash ", host->second, ", guest hash ", hash,
			            " (rtt ", roundTrip(), " peak ", roundTripPeak(), ")");
		}
		mHostHashes.erase(mHostHashes.begin(), host + 1);
	}
	else
	{
		mOwnHashes.emplace_back(step, hash);
		if (mOwnHashes.size() > 64)
			mOwnHashes.erase(mOwnHashes.begin());
	}
}

void LanSession::sendClientInput(const Step& step, uint8_t power)
{
	if (mStatus != Status::READY || mRole != Role::GUEST || !mClient)
		return;

	++mOwnInputSeq;
	if (power > 0)
		++mOwnPowerSeq;

	RakNet::BitStream s;
	s.Write((unsigned char)ID_LAN_CLIENT_INPUT);
	s.Write((unsigned char)mMatchId);
	s.Write((unsigned int)mOwnInputSeq);
	s.Write((unsigned char)step.flags);
	s.Write((short)step.target);
	s.Write((unsigned char)power);
	s.Write((unsigned char)mOwnPowerSeq);
	s.Write((unsigned int)SDL_GetTicks());

	mClient->Send(&s, HIGH_PRIORITY, UNRELIABLE_SEQUENCED, 1);
	++mPacketsOut;
}

void LanSession::sendSnapshot(int step, const DuelMatchState& state, const std::vector<MatchEvent>& events, const int sets[2])
{
	if (mStatus != Status::READY || mRole != Role::HOST || !mServer || !mHasPeer)
		return;
	RakNet::BitStream s;
	s.Write((unsigned char)ID_LAN_SNAPSHOT);
	s.Write((unsigned char)mMatchId);
	s.Write(step);

	const unsigned now = SDL_GetTicks();
	s.Write((unsigned int)mEchoTime);
	s.Write((unsigned short)std::min<unsigned>(mEchoReceived ? now - mEchoReceived : 0, 60000));

	DuelMatchState copy = state;
	std::shared_ptr<GenericOut> out = createGenericWriter(&s);
	out->generic<DuelMatchState>(copy);
	s.Write((unsigned char)sets[0]);
	s.Write((unsigned char)sets[1]);

	// the events of this step and of the 3 before it, each with its age in steps
	// (the guest takes each once)
	while (!mRecentEvents.empty() && (mRecentEvents.front().first <= step - 4 || mRecentEvents.front().first > step))
		mRecentEvents.pop_front();
	if (!events.empty())
		mRecentEvents.emplace_back(step, events);
	std::size_t count = 0;
	for (const auto& r : mRecentEvents)
		count += r.second.size();
	count = std::min<std::size_t>(count, 255);
	s.Write((unsigned char)count);
	std::size_t written = 0;
	for (const auto& r : mRecentEvents)
		for (const auto& e : r.second)
		{
			if (written++ >= count)
				break;
			s.Write((unsigned char)(step - r.first));
			s.Write((unsigned char)e.event);
			s.Write((unsigned char)e.side);
			s.Write(e.intensity);
		}

	PlayerID peer;
	peer.binaryAddress = mPeerAddress;
	peer.port = mPeerPort;
	mServer->Send((const char*)s.GetData(), s.GetNumberOfBytesUsed(), HIGH_PRIORITY, UNRELIABLE_SEQUENCED, 0, peer, false);
	++mPacketsOut;
	++mTraceSent;
	mTraceSentBytes += s.GetNumberOfBytesUsed();
	mTraceSentMax = std::max(mTraceSentMax, (int)s.GetNumberOfBytesUsed());
}

void LanSession::sendMatchInfo(int timeMs, const std::vector<int>& stats)
{
	if (mStatus != Status::READY || mRole != Role::HOST || !mHasPeer)
		return;
	RakNet::BitStream s;
	s.Write((unsigned char)ID_LAN_MATCH_INFO);
	s.Write((unsigned char)mMatchId);
	s.Write(timeMs);
	const std::size_t n = std::min<std::size_t>(stats.size(), 255);
	s.Write((unsigned char)n);
	for (std::size_t i = 0; i < n; ++i)
		s.Write((unsigned short)std::max(0, std::min(65535, stats[i])));
	sendLoose(s.GetData(), s.GetNumberOfBytesUsed());
}

bool LanSession::takeMatchInfo(int& timeMs, std::vector<int>& stats)
{
	if (!mMatchInfoNew)
		return false;
	mMatchInfoNew = false;
	timeMs = mMatchInfoTime;
	stats = mMatchInfoStats;
	return true;
}

void LanSession::traceStats()
{
	if (!LanTrace::active())
		return;
	const unsigned now = SDL_GetTicks();
	if (now - mTraceStatsAt < 1000)
		return;
	mTraceStatsAt = now;
	RakNetStatisticsStruct* st = nullptr;
	if (mServer && mHasPeer)
	{
		PlayerID peer;
		peer.binaryAddress = mPeerAddress;
		peer.port = mPeerPort;
		st = mServer->GetStatistics(peer);
	}
	else if (mClient)
		st = mClient->GetStatistics();
	if (!st)
		return;
	// N,packets_sent,packets_recv,bytes_sent,bytes_recv,resends,on_resend_queue,split_msgs,total_splits,
	//   waiting_reassembly,out_queue,window,seq_out_of_order,seq_in_order,dup_msgs,bad_crc,ping,rtt,peak
	LanTrace::rowf('N', "%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%d,%d,%d", st->packetsSent, st->packetsReceived,
	               st->totalBitsSent / 8, st->bitsReceived / 8, st->messageResends, st->messagesOnResendQueue,
	               st->numberOfSplitMessages, st->totalSplits, st->messagesWaitingForReassembly, st->internalOutputQueueSize,
	               st->windowSize, st->sequencedMessagesOutOfOrder, st->sequencedMessagesInOrder, st->duplicateMessagesReceived,
	               st->packetsWithBadCRCReceived, ping(), roundTrip(), roundTripPeak());
}

void LanSession::deliverSnapshot(Snapshot&& snap, unsigned length)
{
	const int snapStep = snap.step;
	const int snapEvents = (int)snap.events.size();
	measureArrival(snapStep);
	mSnapshotQueue.push_back(std::move(snap));
	bool overflow = false;
	if (mSnapshotQueue.size() > 32)
	{
		mSnapshotQueue.pop_front();
		overflow = true;
		++mTraceOverflow;
	}
	if (LanTrace::active())
	{
		// S,step,step_gap,bytes,gap_ms,queue,overflow,events,rtt
		const double t = LanTrace::now();
		LanTrace::rowf('S', "%d,%d,%u,%.2f,%d,%d,%d,%d", snapStep, mTraceSnapStep < 0 ? 0 : snapStep - mTraceSnapStep, length,
		               mTraceSnapAt < 0 ? 0.0 : t - mTraceSnapAt, (int)mSnapshotQueue.size(), overflow ? 1 : 0, snapEvents,
		               roundTrip());
		mTraceSnapAt = t;
		mTraceSnapStep = snapStep;
	}
}

void LanSession::measureArrival(int step)
{
	// how late each snapshot comes against the best of the recent ones
	// (the time it would have come with no jitter at all): the buffer has to
	// hold about that much, or the guest's screen stops and then hurries
	const double now = (double)SDL_GetPerformanceCounter() * 1000.0 / (double)SDL_GetPerformanceFrequency();
	const double nominal = 1000.0 / std::max(10, mSettings.gameFps);
	if (!mArrivals.empty())
	{
		const std::pair<double, int>& last = mArrivals.back();
		const int ds = step - last.second;
		const double dt = now - last.first;
		if (ds <= 0 || ds > 30 || dt > 600.0)
		{
			// a pause, a reset or a new match: start over
			mArrivals.clear();
			mLateness.clear();
		}
	}
	if (mArrivals.empty())
	{
		mArrivalStart = now;
		mArrivalStartStep = step;
	}
	// the host's real step time: the whole stream's (the jitter of its two
	// ends spread over all of it), the nominal one for its first 2 seconds
	const int span = step - mArrivalStartStep;
	mStepMsEst = nominal;
	if (now - mArrivalStart > 2000.0 && span > 0)
		mStepMsEst = std::min(nominal * 1.5, std::max(nominal / 1.5, (now - mArrivalStart) / span));
	double best = now;
	for (const std::pair<double, int>& a : mArrivals)
		best = std::min(best, a.first + (step - a.second) * mStepMsEst);
	mArrivals.emplace_back(now, step);
	if (mArrivals.size() > 90)
		mArrivals.pop_front();
	mLateness.push_back((float)(now - best));
	if (mLateness.size() > 270)
		mLateness.pop_front();
	if (++mLateCount >= 15 && mLateness.size() >= 30)
	{
		mLateCount = 0;
		std::vector<float> s(mLateness.begin(), mLateness.end());
		const std::size_t k = s.size() * 95 / 100;
		std::nth_element(s.begin(), s.begin() + k, s.end());
		mLateP95 = s[k];
		// one step of margin, plus the jitter in steps
		const int target = 1 + (int)std::ceil(mLateP95 / mStepMsEst - 0.25);
		mBufferTarget = std::max(1, std::min(6, target));
	}
}

void LanSession::releaseJitter()
{
	if (mJitterHold.empty())
		return;
	const double now = (double)SDL_GetPerformanceCounter() * 1000.0 / (double)SDL_GetPerformanceFrequency();
	while (!mJitterHold.empty() && mJitterHold.front().at <= now)
	{
		HeldSnapshot h = std::move(mJitterHold.front());
		mJitterHold.pop_front();
		deliverSnapshot(std::move(h.snap), h.length);
	}
}

bool LanSession::takeSnapshot(Snapshot& out)
{
	if (mSnapshotQueue.empty())
		return false;
	out = std::move(mSnapshotQueue.front());
	mSnapshotQueue.pop_front();
	return true;
}

void LanSession::requestRematch()
{
	if (mRematchLocal || mStatus != Status::READY)
		return;
	const unsigned char id = ID_LAN_REMATCH;
	if (mRematchRemote)
	{
		// the other phone asked first: from here on the messages are the new match's
		resetMatch();
		mRematchGo = true;
		send(&id, 1);
		LanLog::log("rematch: both want it");
		return;
	}
	mRematchLocal = true;
	send(&id, 1);
	LanLog::log("rematch asked");
}

bool LanSession::takeRematch()
{
	if (!mRematchGo)
		return false;
	mRematchGo = false;
	// the next match: other random numbers, the same on both phones
	mSettings.seed = mSettings.seed * 1103515245u + 12345u;
	return true;
}

// ---------------------------------------------------------------------------
//  finding hosts
// ---------------------------------------------------------------------------

LanFinder::LanFinder() : mPing(new RakClient)
{
}

LanFinder::~LanFinder()
{
	mPing->Disconnect(10);
}

void LanFinder::rescan()
{
	mLastPing = 0;
	mLastSweep = 0;
	mStartTime = SDL_GetTicks();
}

void LanFinder::clearHosts()
{
	mHosts.clear();
	while (mPing && mPing->Receive())
	{
		// drain socket queue to drop any pending in-flight packets
	}
}

void LanFinder::pingAddress(const std::string& address)
{
	if (address.empty() || address == "255.255.255.255")
		return;
	auto colon = address.find(':');
	std::string host = colon != std::string::npos ? address.substr(0, colon) : address;
	int port = colon != std::string::npos ? std::atoi(address.substr(colon + 1).c_str()) : LanSession::PORT;
	mPing->PingServer(host.c_str(), port, 0, false);
}

void LanFinder::update()
{
	const unsigned now = SDL_GetTicks();
	if (mStartTime == 0)
		mStartTime = now;

	// Broadcast discovery every 1000ms: lightweight, connectionless UDP broadcast.
	// Updates host presence, settings, and round-trip ping time cleanly without connection overhead.
	const unsigned interval = 1000;
	if (mLastPing == 0 || now - mLastPing >= interval)
	{
		mLastPing = std::max(1u, now);

		bool doSubnetSweep = mHosts.empty() || mLastSweep == 0 || (now - mLastSweep >= 3000);
		if (doSubnetSweep)
			mLastSweep = now;

		// 1. Standard global broadcast (works on normal Wi-Fi / Ethernet where default route is the LAN)
		mPing->PingServer("255.255.255.255", LanSession::PORT, 0, true);

		// Also ping already discovered hosts directly to refresh ping/status
		for (const auto& h : mHosts)
		{
			pingAddress(h.address);
		}

		// 2. Interface directed broadcast & subnet sweeps (essential when creating or joining a mobile Hotspot)
		auto interfaces = getNetworkInterfaces();
		std::string selected = LanSession::selectedInterface();

		for (const auto& ifa : interfaces)
		{
			if (ifa.isLoopback || ifa.ip.empty() || ifa.ip == "0.0.0.0")
				continue;

			// If a specific interface is selected, only query that one
			if (!selected.empty() && ifa.name != selected)
				continue;

			// If Auto mode, skip cellular or VPN unless selected
			if (selected.empty() && (ifa.isCellular || ifa.isVpn || !ifa.isUp))
				continue;

			// Subnet directed broadcast (e.g. 192.168.43.255, 10.249.148.255)
			// Matches the interface route specifically so the kernel routes it through the AP/Wi-Fi adapter
			if (!ifa.broadcast.empty() && ifa.broadcast != "255.255.255.255")
			{
				mPing->PingServer(ifa.broadcast.c_str(), LanSession::PORT, 0, true);
			}

#if !defined(_WIN32)
			// Direct unicast to known ARP neighbors on this interface
			// (Bypasses AP broadcast suppression on Android hotspot bridge)
			auto arpIps = getArpNeighbors(ifa.name);
			for (const auto& aip : arpIps)
			{
				if (aip != ifa.ip)
				{
					mPing->PingServer(aip.c_str(), LanSession::PORT, 0, true);
				}
			}

			// Direct unicast to default gateway for this interface
			std::string gw = getDefaultGatewayForInterface(ifa.name);
			if (!gw.empty() && gw != ifa.ip && gw != "0.0.0.0")
			{
				mPing->PingServer(gw.c_str(), LanSession::PORT, 0, true);
			}
#endif

			auto dotPos = ifa.ip.rfind('.');
			if (dotPos != std::string::npos)
			{
				std::string prefix = ifa.ip.substr(0, dotPos + 1);
				int hostNum = std::atoi(ifa.ip.substr(dotPos + 1).c_str());

				// If it's a hotspot interface OR the explicitly selected interface:
				// Sweep subnet clients with direct unicast UDP pings
				if (ifa.isHotspot || (!selected.empty() && ifa.name == selected))
				{
					if (doSubnetSweep)
					{
						for (int id = 1; id <= 40; ++id)
						{
							if (id != hostNum)
							{
								std::string clientIp = prefix + std::to_string(id);
								mPing->PingServer(clientIp.c_str(), LanSession::PORT, 0, true);
							}
						}
						if (hostNum > 40)
						{
							for (int id = std::max(1, hostNum - 5); id <= std::min(254, hostNum + 20); ++id)
							{
								if (id != hostNum)
								{
									std::string clientIp = prefix + std::to_string(id);
									mPing->PingServer(clientIp.c_str(), LanSession::PORT, 0, true);
								}
							}
						}
					}
				}
				else if (ifa.ip.find("192.168.43.") == 0 || ifa.ip.find("192.168.44.") == 0 || ifa.ip.find("192.168.49.") == 0)
				{
					std::string gw1 = prefix + "1";
					if (gw1 != ifa.ip)
						mPing->PingServer(gw1.c_str(), LanSession::PORT, 0, true);
				}
			}
		}

		// 3. Fallback only when broadcast is blocked by network and no hosts found:
		// ping the last known address directly
		if (mHosts.empty())
		{
			UserConfig cfg;
			if (cfg.loadFile("config.xml"))
			{
				std::string last = cfg.getString("lan_last_address");
				if (!last.empty() && last != "255.255.255.255")
				{
					pingAddress(last);
				}
			}
		}
	}
	while (packet_ptr packet = mPing->Receive())
	{
		if (packet->data[0] != ID_PONG)
			continue;
		const std::string address = std::string(mPing->PlayerIDToDottedIP(packet->playerId)) + ":" + std::to_string(packet->playerId.port);
		DiscoveredHost host;
		host.address = address;
		host.lastSeen = now;
		host.pingMs = -1;

		const unsigned char* d = packet->data + 1;
		int remaining = packet->length - 1;

		// Ping responses include RakNet's 4-byte sendPingTime
		if (remaining >= 4 + 3 && d[4] == 'B' && d[5] == 'V' && d[6] == '3')
		{
			unsigned int sendPingTime = 0;
			memcpy(&sendPingTime, d, 4);
			const unsigned int rakNow = RakNet::GetTime();
			if (sendPingTime > 0 && rakNow >= sendPingTime)
				host.pingMs = (int)(rakNow - sendPingTime);
			d += 4;
			remaining -= 4;
		}

		if (remaining >= 3 && d[0] == 'B' && d[1] == 'V' && d[2] == '3')
		{
			d += 3;
			remaining -= 3;
			std::string name;
			while (remaining > 0 && *d != '\0')
			{
				name.push_back((char)*d);
				++d;
				--remaining;
			}
			if (remaining > 0 && *d == '\0') { ++d; --remaining; }
			host.name = name;

			std::string rules;
			while (remaining > 0 && *d != '\0')
			{
				rules.push_back((char)*d);
				++d;
				--remaining;
			}
			if (remaining > 0 && *d == '\0') { ++d; --remaining; }
			host.rules = rules;

			if (remaining >= (int)sizeof(uint16_t))
			{
				uint16_t pts = 0;
				memcpy(&pts, d, sizeof(uint16_t));
				host.points = pts;
				d += sizeof(uint16_t);
				remaining -= sizeof(uint16_t);
			}
			if (remaining >= 1) { host.abilities = (*d != 0); ++d; --remaining; }
			if (remaining >= 1) { host.serveBeta = (*d != 0); ++d; --remaining; }
			if (remaining >= 1) { host.tempo = (*d != 0); ++d; --remaining; }
			if (remaining >= (int)sizeof(uint16_t))
			{
				uint16_t fps = 0;
				memcpy(&fps, d, sizeof(uint16_t));
				if (fps > 0)
					host.gameFps = fps;
				d += sizeof(uint16_t);
				remaining -= sizeof(uint16_t);
			}
		}

		// Fallback ping estimation if no RakNet timestamp was returned
		if (host.pingMs < 0 && mLastPing > 0 && now >= mLastPing)
			host.pingMs = (int)(now - mLastPing);

		auto it = std::find_if(mHosts.begin(), mHosts.end(), [&](const DiscoveredHost& h) {
			return h.address == host.address;
		});
		if (it == mHosts.end())
		{
			mHosts.push_back(host);
			LanLog::log("found host at ", host.address, " (", host.name, ", ", host.points, " pts, ", host.gameFps, " fps, ping ", host.pingMs, "ms)");
		}
		else
		{
			it->lastSeen = now;
			if (!host.name.empty())
				it->name = host.name;
			if (!host.rules.empty())
				it->rules = host.rules;
			if (host.points > 0)
				it->points = host.points;
			if (host.gameFps > 0)
				it->gameFps = host.gameFps;
			it->abilities = host.abilities;
			it->serveBeta = host.serveBeta;
			it->tempo = host.tempo;
			if (host.pingMs >= 0)
			{
				// Smooth ping using exponential moving average (like in-game RTT calculator)
				if (it->pingMs < 0)
					it->pingMs = host.pingMs;
				else
					it->pingMs = (int)std::lround(it->pingMs * 0.85f + host.pingMs * 0.15f);
			}
		}
	}
	// a host that stopped answering (it started a match, or closed)
	for (std::size_t i = 0; i < mHosts.size();)
	{
		if (now - mHosts[i].lastSeen > 5000)
		{
			mHosts.erase(mHosts.begin() + i);
		}
		else
			++i;
	}
}
