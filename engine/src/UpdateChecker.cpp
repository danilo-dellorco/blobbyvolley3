#include "UpdateChecker.h"

#include "Global.h"

#include <SDL.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <functional>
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
	/// the release manifest in the repo (update/latest.json, written by
	/// tools/build/publish_release.ps1): raw.githubusercontent.com has no API rate
	/// limit (60 an hour per address on api.github.com)
	constexpr const char* MANIFEST_URL =
		"https://raw.githubusercontent.com/danilo-dellorco/blobbyvolley3/main/update/latest.json";
	/// the beta channel (Settings -> "beta updates"): update/beta.json, the last
	/// pre-release (publish_release.ps1 -Beta); the newer of the two is offered
	constexpr const char* BETA_MANIFEST_URL =
		"https://raw.githubusercontent.com/danilo-dellorco/blobbyvolley3/main/update/beta.json";
	bool gBeta = false;
	std::string gReleaseUrl;   ///< the page of the version offered (under gMutex)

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

	// the in-app update
	std::string gAssetUrl;   ///< the latest release's package for this platform (under gMutex)
	std::atomic<int> gInstall{static_cast<int>(UpdateChecker::Install::Idle)};
	std::atomic<long long> gGot{0}, gTotal{-1};

	void setInstall(UpdateChecker::Install s) { gInstall = static_cast<int>(s); }

	/// the package of this platform in the manifest: "android" (the .apk) or
	/// "windows" (blobby-windows-<version>.zip); empty elsewhere
	std::string extractJsonString(const std::string& json, const std::string& key);

	std::string findAsset(const std::string& json)
	{
#if defined(__ANDROID__)
		return extractJsonString(json, "android");
#elif defined(_WIN32)
		return extractJsonString(json, "windows");
#else
		(void)json;
		return {};
#endif
	}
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

	/// GET \p url over https (redirects followed: GitHub sends the assets from
	/// another host); every chunk goes to \p sink with the Content-Length (0 if
	/// none). False on any error or a status other than 200.
	bool winHttpGet(const std::wstring& url, const wchar_t* headers, DWORD timeoutMs,
	                const std::function<bool(const char*, DWORD, unsigned long long)>& sink)
	{
		std::vector<wchar_t> host(256), path(4096);
		URL_COMPONENTS uc{};
		uc.dwStructSize = sizeof(uc);
		uc.lpszHostName = host.data();
		uc.dwHostNameLength = static_cast<DWORD>(host.size());
		uc.lpszUrlPath = path.data();
		uc.dwUrlPathLength = static_cast<DWORD>(path.size());
		if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc))
			return false;
		// the query string stays part of lpszUrlPath (no lpszExtraInfo buffer)
		const std::wstring hostName(uc.lpszHostName, uc.dwHostNameLength);
		const std::wstring urlPath(uc.lpszUrlPath, uc.dwUrlPathLength);

		WinHttpHandle session{WinHttpOpen(
			L"BlobbyVolley3/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
			WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
		if (!session)
			return false;
		WinHttpSetTimeouts(session.handle, timeoutMs, timeoutMs, timeoutMs, timeoutMs);

		WinHttpHandle connect{WinHttpConnect(session.handle, hostName.c_str(), uc.nPort, 0)};
		if (!connect)
			return false;
		WinHttpHandle request{WinHttpOpenRequest(
			connect.handle, L"GET", urlPath.c_str(), nullptr, WINHTTP_NO_REFERER,
			WINHTTP_DEFAULT_ACCEPT_TYPES, uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0)};
		if (!request)
			return false;

		if (!WinHttpSendRequest(request.handle, headers ? headers : WINHTTP_NO_ADDITIONAL_HEADERS,
		                        headers ? static_cast<DWORD>(-1) : 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
		    !WinHttpReceiveResponse(request.handle, nullptr))
		{
			return false;
		}

		DWORD statusCode = 0;
		DWORD statusSize = sizeof(statusCode);
		if (!WinHttpQueryHeaders(request.handle, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
		                         WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize,
		                         WINHTTP_NO_HEADER_INDEX) ||
		    statusCode != 200)
		{
			return false;
		}
		unsigned long long total = 0;
		{
			wchar_t len[32] = {};
			DWORD lenSize = sizeof(len);
			if (WinHttpQueryHeaders(request.handle, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX,
			                        len, &lenSize, WINHTTP_NO_HEADER_INDEX))
				total = _wcstoui64(len, nullptr, 10);
		}

		std::vector<char> buf(64 * 1024);
		while (true)
		{
			DWORD avail = 0;
			if (!WinHttpQueryDataAvailable(request.handle, &avail))
				return false;
			if (avail == 0)
				return true;
			DWORD read = 0;
			if (!WinHttpReadData(request.handle, buf.data(), std::min<DWORD>(avail, static_cast<DWORD>(buf.size())), &read))
				return false;
			if (read == 0)
				return true;
			if (!sink(buf.data(), read, total))
				return false;
		}
	}

	std::wstring widen(const std::string& utf8);

	std::string fetchJson(const char* url)
	{
		std::string body;
		const bool ok = winHttpGet(
			widen(url),
			nullptr, 5000,
			[&body](const char* data, DWORD n, unsigned long long) {
				body.append(data, n);
				return body.size() <= 512 * 1024;
			});
		return ok ? body : std::string{};
	}

	std::wstring widen(const std::string& utf8)
	{
		if (utf8.empty())
			return {};
		const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, nullptr, 0);
		std::wstring out(n > 0 ? n - 1 : 0, L'\0');
		if (n > 1)
			MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, &out[0], n);
		return out;
	}

	/// waits for the game to quit, unpacks the zip over the game's folder
	/// (blobby.exe, the DLLs, data/; the player's data is in %APPDATA%) and starts it again
	constexpr const char* UPDATE_SCRIPT = R"PS(param([int]$GamePid, [string]$Zip, [string]$Dest)
try { Wait-Process -Id $GamePid -Timeout 60 -ErrorAction SilentlyContinue } catch {}
$x = Join-Path (Split-Path -Parent $Zip) 'x'
try {
    if (Test-Path -LiteralPath $x) { Remove-Item -LiteralPath $x -Recurse -Force }
    # not Expand-Archive: in Windows PowerShell 5.1 it can fail ("ExtractToDirectory", 3 arguments)
    try {
        Add-Type -AssemblyName System.IO.Compression.FileSystem
        [System.IO.Compression.ZipFile]::ExtractToDirectory($Zip, $x)
    } catch {
        New-Item -ItemType Directory -Force -Path $x | Out-Null
        tar.exe -xf $Zip -C $x
    }
    $src = Get-ChildItem -LiteralPath $x -Directory | Select-Object -First 1
    if ($src -and (Test-Path -LiteralPath (Join-Path $src.FullName 'blobby.exe'))) {
        Copy-Item -Path (Join-Path $src.FullName '*') -Destination $Dest -Recurse -Force
    }
} catch { $_ | Out-File -LiteralPath (Join-Path (Split-Path -Parent $Zip) 'update.log') }
Start-Process -FilePath (Join-Path $Dest 'blobby.exe') -WorkingDirectory $Dest
)PS";

	/// the update thread: the zip to %TEMP%\blobby-update, then the script above
	void windowsInstall(std::string url)
	{
		auto fail = [] { setInstall(UpdateChecker::Install::Failed); };

		wchar_t tmp[MAX_PATH + 1] = {};
		if (!GetTempPathW(MAX_PATH, tmp))
			return fail();
		const std::wstring dir = std::wstring(tmp) + L"blobby-update";
		CreateDirectoryW(dir.c_str(), nullptr);
		const std::wstring zip = dir + L"\\update.zip";

		FILE* f = _wfopen(zip.c_str(), L"wb");
		if (!f)
			return fail();
		bool written = true;
		const bool ok = winHttpGet(widen(url), nullptr, 30000,
			[&](const char* data, DWORD n, unsigned long long total) {
				if (fwrite(data, 1, n, f) != n)
					return written = false;
				gTotal = total > 0 ? static_cast<long long>(total) : -1;
				gGot += n;
				return true;
			});
		fclose(f);
		if (!ok || !written || gGot.load() == 0)
			return fail();

		const std::wstring script = dir + L"\\update.ps1";
		FILE* s = _wfopen(script.c_str(), L"wb");
		if (!s)
			return fail();
		fputs(UPDATE_SCRIPT, s);
		fclose(s);

		// the game's folder, without the trailing backslash (it would escape the quote)
		std::wstring dest;
		if (char* base = SDL_GetBasePath())
		{
			dest = widen(base);
			SDL_free(base);
		}
		while (!dest.empty() && (dest.back() == L'\\' || dest.back() == L'/'))
			dest.pop_back();
		if (dest.empty())
			return fail();

		std::wstring cmd = L"powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File \"" +
			script + L"\" -GamePid " + std::to_wstring(GetCurrentProcessId()) +
			L" -Zip \"" + zip + L"\" -Dest \"" + dest + L"\"";
		STARTUPINFOW si{};
		si.cb = sizeof(si);
		PROCESS_INFORMATION pi{};
		if (!CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
		                    nullptr, nullptr, &si, &pi))
			return fail();
		CloseHandle(pi.hThread);
		CloseHandle(pi.hProcess);
		// the main menu quits the game: the script waits for it
		setInstall(UpdateChecker::Install::Restart);
	}
#elif defined(__ANDROID__)
	std::string fetchJson(const char* url)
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
				jstring jUrl = env->NewStringUTF(url);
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
	std::string fetchJson(const char* url)
	{
		std::string cmd =
			std::string("curl -fsSL -m 5 -H 'User-Agent: BlobbyVolley3' '") + url + "'";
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
		std::string tag = extractJsonString(json, "version");
		if (!tag.empty() && (tag[0] == 'v' || tag[0] == 'V'))
			tag.erase(0, 1);
		return tag;
	}

	/// major, minor, patch, and 1 for a release / 0 for a pre-release
	/// ("3.9.1-beta" comes before "3.9.1", after "3.9.0")
	std::array<int, 4> parseSemver(const std::string& ver)
	{
		std::array<int, 4> parts{0, 0, 0, ver.find('-') == std::string::npos ? 1 : 0};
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
			bool beta;
			{
				std::lock_guard<std::mutex> lock(gMutex);
				beta = gBeta;
			}
			std::string json = fetchJson(MANIFEST_URL);
			std::string tag = extractTagName(json);
			bool isBeta = false;
			// the beta channel: the pre-release when it is newer than the release
			if (beta)
			{
				const std::string betaJson = fetchJson(BETA_MANIFEST_URL);
				const std::string betaTag = extractTagName(betaJson);
				if (!betaTag.empty() && (tag.empty() || isNewerVersion(betaTag, tag)))
				{
					json = betaJson;
					tag = betaTag;
					isBeta = true;
				}
			}
			const std::string body = extractJsonString(json, "notes");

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
			gAssetUrl = findAsset(json);
			gReleaseUrl = isBeta ? std::string("https://github.com/danilo-dellorco/blobbyvolley3/releases/tag/v") + tag : std::string();
			gStatus = isNewerVersion(tag, BLOBBY3_VERSION)
				? UpdateStatus::UpdateAvailable
				: UpdateStatus::UpToDate;
		}).detach();
	}

	void setBetaChannel(bool enabled)
	{
		std::lock_guard<std::mutex> lock(gMutex);
		gBeta = enabled;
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
		std::string url;
		{
			std::lock_guard<std::mutex> lock(gMutex);
			url = gReleaseUrl;
		}
		SDL_OpenURL(url.empty() ? RELEASE_URL : url.c_str());
	}

	void reopenPrompt()
	{
		std::lock_guard<std::mutex> lock(gMutex);
		gPromptDismissed = false;
	}

	bool canInstall()
	{
		std::lock_guard<std::mutex> lock(gMutex);
		return gStatus == UpdateStatus::UpdateAvailable && !gAssetUrl.empty();
	}

	Install installState()
	{
		return static_cast<Install>(gInstall.load());
	}

	float installProgress()
	{
		const long long total = gTotal.load();
		if (total <= 0)
			return -1.f;
		return std::min(1.f, static_cast<float>(gGot.load()) / static_cast<float>(total));
	}

	void startInstall()
	{
		const Install now = installState();
		if (now == Install::Downloading || now == Install::Installing || now == Install::Restart)
			return;
		std::string url;
		{
			std::lock_guard<std::mutex> lock(gMutex);
			url = gAssetUrl;
		}
		if (url.empty())
		{
			setInstall(Install::Failed);
			return;
		}
		gGot = 0;
		gTotal = -1;
		setInstall(Install::Downloading);
#if defined(__ANDROID__)
		// Blobby.kt downloads it, then the PackageInstaller session (the system asks to confirm)
		JNIEnv* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
		jobject activity = static_cast<jobject>(SDL_AndroidGetActivity());
		bool started = false;
		if (env && activity)
		{
			jclass cls = env->GetObjectClass(activity);
			jmethodID mid = cls ? env->GetMethodID(cls, "installUpdate", "(Ljava/lang/String;)Z") : nullptr;
			if (mid)
			{
				jstring jUrl = env->NewStringUTF(url.c_str());
				started = env->CallBooleanMethod(activity, mid, jUrl);
				if (env->ExceptionCheck())
				{
					env->ExceptionClear();
					started = false;
				}
				env->DeleteLocalRef(jUrl);
			}
			else if (env->ExceptionCheck())
			{
				env->ExceptionClear();
			}
			if (cls)
				env->DeleteLocalRef(cls);
		}
		if (activity)
			env->DeleteLocalRef(activity);
		if (!started)
			setInstall(Install::Failed);
#elif defined(_WIN32)
		std::thread(windowsInstall, url).detach();
#else
		setInstall(Install::Failed);
#endif
	}
}

#if defined(__ANDROID__)
extern "C" JNIEXPORT void JNICALL
Java_it_sixpain_blobby3_Blobby_nativeUpdateProgress(JNIEnv*, jobject, jlong got, jlong total)
{
	gGot = got;
	gTotal = total;
	// all of it: the system installer opens next
	if (total > 0 && got >= total)
		setInstall(UpdateChecker::Install::Installing);
}

extern "C" JNIEXPORT void JNICALL
Java_it_sixpain_blobby3_Blobby_nativeUpdateFailed(JNIEnv*, jobject)
{
	setInstall(UpdateChecker::Install::Failed);
}
#endif
