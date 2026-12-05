#include "UpdateChecker.h"

#include "Global.h"

#include <SDL.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>
#elif defined(__ANDROID__)
#include <jni.h>
#endif

namespace
{
	constexpr const char* API_URL =
		"https://api.github.com/repos/danilo-dellorco/blobbyvolley3/releases/latest";

	std::mutex gMutex;
	UpdateStatus gStatus = UpdateStatus::Idle;
	std::string gLatestVersion;
	std::string gLatestNotes;
	bool gCheckedOnce = false;
	Uint64 gLastCheck = 0;       ///< SDL ticks of the last finished check
	bool gAutoCheck = true;
	std::string gSkippedVersion;
	bool gPromptDismissed = false;
	/// the automatic check again after this long (the app can stay open for days on Android)
	constexpr Uint64 RECHECK_MS = 30 * 60 * 1000;

#ifdef _WIN32
	struct WinHttpHandle
	{
		HINTERNET handle = nullptr;
		~WinHttpHandle()
		{
			if (handle)
				WinHttpCloseHandle(handle);
		}
		explicit operator bool() const { return handle != nullptr; }
	};

	std::string fetchLatestJson()
	{
		WinHttpHandle session{WinHttpOpen(
			L"BlobbyVolley3/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
			WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
		if (!session)
			return {};

		WinHttpSetTimeouts(session.handle, 5000, 5000, 5000, 5000);

		WinHttpHandle connect{WinHttpConnect(session.handle, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0)};
		if (!connect)
			return {};

		const wchar_t* path = L"/repos/danilo-dellorco/blobbyvolley3/releases/latest";
		WinHttpHandle request{WinHttpOpenRequest(
			connect.handle, L"GET", path, nullptr, WINHTTP_NO_REFERER,
			WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)};
		if (!request)
			return {};

		const wchar_t* headers = L"Accept: application/vnd.github+json\r\n";
		if (!WinHttpSendRequest(request.handle, headers, static_cast<DWORD>(-1),
		                        WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
		    !WinHttpReceiveResponse(request.handle, nullptr))
		{
			return {};
		}

		DWORD statusCode = 0;
		DWORD statusSize = sizeof(statusCode);
		if (!WinHttpQueryHeaders(request.handle, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
		                         WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize,
		                         WINHTTP_NO_HEADER_INDEX) ||
		    statusCode != 200)
		{
			return {};
		}

		std::string body;
		DWORD avail = 0;
		while (WinHttpQueryDataAvailable(request.handle, &avail) && avail > 0)
		{
			std::vector<char> buf(avail);
			DWORD read = 0;
			if (!WinHttpReadData(request.handle, buf.data(), avail, &read) || read == 0)
				break;
			body.append(buf.data(), read);
			if (body.size() > 512 * 1024)
				break;
		}
		return body;
	}
#elif defined(__ANDROID__)
	std::string fetchLatestJson()
	{
		JNIEnv* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
		jobject activity = static_cast<jobject>(SDL_AndroidGetActivity());
		if (!env || !activity)
			return {};

		std::string result;
		jclass cls = env->GetObjectClass(activity);
		if (cls)
		{
			jmethodID mid = env->GetMethodID(cls, "fetchHttps", "(Ljava/lang/String;)Ljava/lang/String;");
			if (mid)
			{
				jstring jUrl = env->NewStringUTF(API_URL);
				auto jResp = static_cast<jstring>(env->CallObjectMethod(activity, mid, jUrl));
				if (env->ExceptionCheck())
				{
					env->ExceptionClear();
				}
				else if (jResp)
				{
					const char* utf = env->GetStringUTFChars(jResp, nullptr);
					if (utf)
					{
						result = utf;
						env->ReleaseStringUTFChars(jResp, utf);
					}
					env->DeleteLocalRef(jResp);
				}
				env->DeleteLocalRef(jUrl);
			}
			env->DeleteLocalRef(cls);
		}
		env->DeleteLocalRef(activity);
		return result;
	}
#else
	std::string fetchLatestJson()
	{
		std::string cmd =
			std::string("curl -fsSL -m 5 -H 'Accept: application/vnd.github+json' "
			            "-H 'User-Agent: BlobbyVolley3' '") + API_URL + "'";
		FILE* pipe = popen(cmd.c_str(), "r");
		if (!pipe)
			return {};
		std::string body;
		std::array<char, 4096> buf{};
		while (fgets(buf.data(), static_cast<int>(buf.size()), pipe))
		{
			body += buf.data();
			if (body.size() > 512 * 1024)
				break;
		}
		int rc = pclose(pipe);
		return (rc == 0) ? body : std::string{};
	}
#endif

	/// Extracts and unescapes a JSON string field value for \p key.
	std::string extractJsonString(const std::string& json, const std::string& key)
	{
		const std::string needle = "\"" + key + "\"";
		auto pos = json.find(needle);
		if (pos == std::string::npos)
			return {};
		pos = json.find(':', pos + needle.size());
		if (pos == std::string::npos)
			return {};
		pos = json.find('"', pos + 1);
		if (pos == std::string::npos)
			return {};

		std::string out;
		for (std::size_t i = pos + 1; i < json.size(); ++i)
		{
			const char c = json[i];
			if (c == '"')
				return out;
			if (c == '\\' && i + 1 < json.size())
			{
				const char esc = json[++i];
				switch (esc)
				{
					case 'n': out.push_back('\n'); break;
					case 'r': out.push_back('\r'); break;
					case 't': out.push_back('\t'); break;
					case '"': out.push_back('"'); break;
					case '\\': out.push_back('\\'); break;
					case '/': out.push_back('/'); break;
					default: out.push_back(esc); break;
				}
			}
			else
			{
				out.push_back(c);
			}
		}
		return {};
	}

	std::string extractTagName(const std::string& json)
	{
		std::string tag = extractJsonString(json, "tag_name");
		if (!tag.empty() && (tag[0] == 'v' || tag[0] == 'V'))
			tag.erase(0, 1);
		return tag;
	}

	std::array<int, 3> parseSemver(const std::string& ver)
	{
		std::array<int, 3> parts{0, 0, 0};
		std::istringstream iss(ver);
		std::string token;
		for (int i = 0; i < 3 && std::getline(iss, token, '.'); ++i)
		{
			int val = 0;
			for (char c : token)
			{
				if (!std::isdigit(static_cast<unsigned char>(c)))
					break;
				val = val * 10 + (c - '0');
			}
			parts[i] = val;
		}
		return parts;
	}

	bool isNewerVersion(const std::string& candidate, const std::string& current)
	{
		return parseSemver(candidate) > parseSemver(current);
	}
}

namespace UpdateChecker
{
	void checkAsync(bool force)
	{
		{
			std::lock_guard<std::mutex> lock(gMutex);
			if (gStatus == UpdateStatus::Checking)
				return;
			if (!force && gCheckedOnce && SDL_GetTicks64() - gLastCheck < RECHECK_MS)
				return;
			gStatus = UpdateStatus::Checking;
		}

		std::thread([]() {
			const std::string json = fetchLatestJson();
			const std::string tag = extractTagName(json);
			const std::string body = extractJsonString(json, "body");

			std::lock_guard<std::mutex> lock(gMutex);
			gCheckedOnce = true;
			gLastCheck = SDL_GetTicks64();
			if (tag.empty())
			{
				gStatus = UpdateStatus::Error;
				return;
			}
			gLatestVersion = tag;
			gLatestNotes = body;
			gStatus = isNewerVersion(tag, BLOBBY3_VERSION)
				? UpdateStatus::UpdateAvailable
				: UpdateStatus::UpToDate;
		}).detach();
	}

	void setAutoCheck(bool enabled)
	{
		std::lock_guard<std::mutex> lock(gMutex);
		gAutoCheck = enabled;
	}

	void autoCheck()
	{
		{
			std::lock_guard<std::mutex> lock(gMutex);
			if (!gAutoCheck || gStatus == UpdateStatus::Checking ||
			    (gCheckedOnce && SDL_GetTicks64() - gLastCheck < RECHECK_MS))
				return;
		}
		checkAsync(false);
	}

	void setSkippedVersion(const std::string& version)
	{
		std::lock_guard<std::mutex> lock(gMutex);
		gSkippedVersion = version;
	}

	bool updateNotSkipped()
	{
		std::lock_guard<std::mutex> lock(gMutex);
		return gStatus == UpdateStatus::UpdateAvailable && gLatestVersion != gSkippedVersion;
	}

	bool shouldPrompt()
	{
		if (!updateNotSkipped())
			return false;
		std::lock_guard<std::mutex> lock(gMutex);
		return !gPromptDismissed;
	}

	void dismissPrompt()
	{
		std::lock_guard<std::mutex> lock(gMutex);
		gPromptDismissed = true;
	}

	UpdateStatus status()
	{
		std::lock_guard<std::mutex> lock(gMutex);
		return gStatus;
	}

	std::string latestVersion()
	{
		std::lock_guard<std::mutex> lock(gMutex);
		return gLatestVersion;
	}

	std::string releaseNotes()
	{
		std::lock_guard<std::mutex> lock(gMutex);
		return gLatestNotes;
	}

	void openReleasePage()
	{
		SDL_OpenURL(RELEASE_URL);
	}
}
