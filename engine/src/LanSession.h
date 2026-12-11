/*=============================================================================
Blobby Volley 3 - a LAN match in lockstep (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <cstdint>
#include <deque>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "Global.h"
#include "MatchSettings.h"
#include "PlayerInput.h"
#include "DuelMatchState.h"
#include "MatchEvents.h"

class RakServer;
class RakClient;
namespace RakNet { class BitStream; }
class IUserConfigReader;
class UserConfig;

/*! \brief The match settings chosen by the host of a LAN match.

	Both phones play with these (not with their own settings), so the two
	simulations are the same. Stored in config.xml as "lan_*".
*/
/*! \brief Match rules and Blobby 3 options (shared with DedicatedServer). */
using LanSettings = MatchSettings;

/// who plays: name, colour, face and accessories (BlobParts)
struct LanPlayer
{
	std::string name;
	unsigned int color = 0;
	bool oscillate = false;
	std::vector<std::string> parts;
	// the story's rewards on the blob (the sender checks it has unlocked them)
	bool glow = false;       ///< Story::glowOn (also on with the rainbow)
	bool aura = false;       ///< Story::auraOn
	bool darkAura = false;   ///< Story::darkAuraOn

	/// the player's own blob: the one of the network side (Settings -> network)
	static LanPlayer fromConfig(const IUserConfigReader& config);
};

/// a choice for network interface selection in the UI
struct LanInterfaceChoice
{
	std::string name;   ///< "" for Auto, or system name like "ap_br_wlan2", "wlan0"
	std::string label;  ///< displayed in UI, e.g. "Auto (10.249.148.8)" or "ap_br_wlan2 (10.249.148.8)"
	std::string ip;     ///< IPv4 address, or ""
};

/*! \brief The connection of a LAN match and everything the two phones tell
	each other.

	The host (left side) opens a RakServer on LanSession::PORT, the guest
	(right side) joins with a RakClient. Both run the whole match
	(LocalGameState::lan): every step needs the input of both players, so
	each phone makes its own a few steps ahead (delaySteps(): from the
	measured round trip) and steps the match only when the other one's has
	arrived. A power tap travels with the input of its step, so it fires in
	the same step on both phones.

	The steps go unreliable, every frame (flush()): each packet carries all
	the own steps the other phone has not confirmed yet, so a lost packet is
	simply covered by the next one. RakNet's reliable stream waits for its
	acks (at most 5 packets in flight, acks held back, a resend after 150 ms
	or more, everything behind a lost packet waits): on Wi-Fi that stopped
	the match all the time. The power pick, the coin toss, pause, checksums
	and rematch are rare: reliable and ordered (one channel).

	One session lives across the states (current()): the LAN screen opens
	it, the match plays on it, back in the LAN screen it is closed.
*/
class LanSession
{
public:
	static constexpr unsigned short PORT = BLOBBY_PORT + 1;
	static constexpr int PROTOCOL = 5;   // 3: the glows of the blob (LanPlayer); 4: the events of the last steps in each snapshot; 5: the match clock and statistics (ID_LAN_MATCH_INFO)
	/// the first steps of a match nobody moves: both phones know them
	static constexpr int PREFILL = 4;
	/// own steps in one packet at most (RakNet's MTU is 576 bytes)
	static constexpr int MAX_STEPS_PER_PACKET = 100;

	enum class Role { HOST, GUEST };
	enum class Status { WAITING, CONNECTING, READY, CLOSED };

	/// one step of one player: the input and a power tap (slot + 1, 0 = none)
	struct Step
	{
		uint8_t flags = 0;
		int16_t target = -1;
		uint8_t power = 0;
		PlayerInputAbs input() const;
		static Step from(const PlayerInputAbs& in, uint8_t power);
	};

	~LanSession();

	/// the session shared by the LAN screen and the match (may be null)
	static std::shared_ptr<LanSession>& current();
	/// opens a game for a guest; nullptr if the port cannot be opened
	static std::shared_ptr<LanSession> host(const LanSettings& settings, const LanPlayer& me);
	/// joins the host at \p address ("ip" or "ip:port")
	static std::shared_ptr<LanSession> join(const std::string& address, const LanPlayer& me);

	/// selected network interface for hosting / discovery ("" for Auto)
	static void setSelectedInterface(const std::string& name);
	static std::string selectedInterface();
	/// available interfaces for UI selection (Auto + non-loopback interfaces)
	static std::vector<LanInterfaceChoice> availableInterfaces();

	/// receives what arrived; call every frame
	void poll();
	/// says goodbye (the other phone shows that the player left) and disconnects
	void close();

	Role role() const { return mRole; }
	Status status() const { return mStatus; }
	/// why the session is closed: "" (closed here) or a text for the player (english)
	const std::string& error() const { return mError; }
	PlayerSide localSide() const { return mRole == Role::HOST ? LEFT_PLAYER : RIGHT_PLAYER; }
	PlayerSide remoteSide() const { return mRole == Role::HOST ? RIGHT_PLAYER : LEFT_PLAYER; }
	const LanSettings& settings() const { return mSettings; }
	const LanPlayer& me() const { return mMe; }
	const LanPlayer& remote() const { return mRemote; }
	/// the host's address in the network, to type on the other phone
	std::string localAddress() const;
	/// average round trip in ms (-1: unknown)
	int ping() const;

	// --- the match: everything below starts again with every match
	/// the next own step (sent by flush())
	void pushStep(const Step& step) { mOwnSteps.push_back(step); }
	int ownSteps() const { return (int)mOwnSteps.size(); }
	const Step& ownStep(int index) const { return mOwnSteps.at(index); }
	/// sends the own steps the other phone does not have yet, and \p played:
	/// the steps played here; every frame (unreliable, at most every few ms)
	void flush(int played, bool now = false);
	/// the other player's step \p index, if it has arrived
	bool remoteStep(int index, Step& out) const;
	/// how many of the other player's steps have arrived (0 .. n-1)
	int remoteSteps() const { return (int)mRemoteSteps.size(); }
	/// the steps the other phone had played (when it last said so)
	int remotePlayed() const { return mRemotePlayed; }
	/// how many steps ahead the own input should be made: enough for half the
	/// round trip and its jitter; \p stepMs: the length of a step
	int delaySteps(float stepMs) const;
	/// round trip of the step packets in ms (smoothed; -1: not measured yet)
	int roundTrip() const { return mRtt < 0 ? -1 : (int)mRtt; }
	int roundTripPeak() const { return mRttPeak < 0 ? -1 : (int)mRttPeak; }
	/// own steps the other phone has confirmed
	int peerHas() const { return mPeerHas; }
	/// step packets sent / received so far (diagnostics)
	int packetsOut() const { return mPacketsOut; }
	int packetsIn() const { return mPacketsIn; }
	/// host: when the guest's latest input arrived (SDL ticks, 0: never)
	unsigned lastInputTicks() const { return mEchoReceived; }

	void sendPick(int ability);
	int remotePick() const { return mRemotePick; }   ///< -1: not yet

	void sendStart(int hostPick, int guestPick);
	bool hasMatchStarted() const { return mMatchStarted; }

	void sendToss(int call, int face);
	bool toss(int& call, int& face) const;          ///< the guest's call has arrived

	void sendPause(bool paused);
	/// a pause / resume of the other player since the last call: true and \p paused
	bool takePause(bool& paused);
	/// during a rally a pause is asked, the other player accepts it (true),
	/// or it is withdrawn / declined (false)
	void sendPauseAsk(bool ask);
	/// an ask / withdrawal of the other player since the last call: true and \p ask
	bool takePauseAsk(bool& ask);

	/// the host's checksum of a step (sync check): sent by the host, compared by the guest
	void sendHash(int step, uint32_t hash);
	/// the guest's own checksum of a step: false once a checksum of the host differs
	void checkHash(int step, uint32_t hash);
	bool outOfSync() const { return mDesyncStep >= 0; }
	int desyncStep() const { return mDesyncStep; }

	struct Snapshot
	{
		int step = -1;
		DuelMatchState state;
		std::vector<MatchEvent> events;
		int sets[2] = {0, 0};       ///< sets won by each side (the host counts them)
	};

	/// Authoritative Client Input (Guest -> Host)
	void sendClientInput(const Step& step, uint8_t power);
	Step latestRemoteStep() const { return mLatestRemoteStep; }
	uint8_t latestRemotePowerSeq() const { return mLatestRemotePowerSeq; }
	bool hasNewRemotePower() const { return mLatestRemoteStep.power > 0 && mLatestRemotePowerSeq != mLastConsumedPowerSeq; }
	void consumeRemotePower(uint8_t seq) { mLastConsumedPowerSeq = seq; }

	/// Host: sends the authoritative state snapshot to the guest
	void sendSnapshot(int step, const DuelMatchState& state, const std::vector<MatchEvent>& events, const int sets[2]);
	/// Guest: retrieves the latest authoritative state snapshot from the host
	bool takeSnapshot(Snapshot& out);
	/// host: the match clock and the statistics (a few times a second, out
	/// of the snapshots: the guest's clock stood still at 00:00, its counts
	/// missed the touches of lost snapshots)
	void sendMatchInfo(int timeMs, const std::vector<int>& stats);
	/// guest: the newest of them since the last call
	bool takeMatchInfo(int& timeMs, std::vector<int>& stats);
	int snapshotCount() const { return (int)mSnapshotQueue.size(); }
	/// guest: the step of the newest snapshot queued (-1: none)
	int newestSnapshotStep() const { return mSnapshotQueue.empty() ? -1 : mSnapshotQueue.back().step; }
	/// guest: how many snapshots to keep queued against the jitter of the
	/// network (1..6, from how late the recent ones came)
	int bufferTarget() const { return mBufferTarget; }
	/// guest: the 95th percentile of how late the recent snapshots came (ms)
	float snapshotLateness() const { return mLateP95; }

	/// chat (ID_LAN_CHAT): the lobby's lines, the quick messages of the match
	/// (QuickChat.h) and "ready" in the lobby. Never part of the simulation;
	/// a phone with the chat off sends READY with "off" and ignores the rest
	enum class Chat : uint8_t { TEXT = 0, QUICK = 1, READY = 2 };
	struct ChatLine { Chat kind = Chat::TEXT; std::string text; unsigned ticks = 0; };
	static constexpr std::size_t CHAT_MAX = 80;   ///< bytes of a line
	void sendChat(Chat kind, const std::string& text);
	bool takeChat(ChatLine& out);   ///< the next line from the other phone (not READY)
	bool remoteReady() const { return mRemoteReady; }
	bool remoteChatOff() const { return mRemoteChatOff; }

	/// another match: true when both asked for it (the session is reset for it)
	void requestRematch();
	bool rematchWanted() const { return mRematchLocal; }
	bool remoteWantsRematch() const { return mRematchRemote; }
	bool takeRematch();

private:
	LanSession() = default;
	void send(const void* data, int length);
	/// unreliable, out of the ordered channel: for words said again and again
	/// (a message lost on the reliable channel holds back all the later ones)
	void sendLoose(const void* data, int length);
	void handle(const unsigned char* data, unsigned length);
	void fail(const std::string& error);
	void resetMatch();
	void writeHello();
	void writeWelcome();
	unsigned mLastHello = 0;            ///< guest: when the hello went out (again until the welcome)
	unsigned mLastWelcomeFlush = 0;     ///< host: periodic retransmit of welcome before kickoff
	// until the match is started both phones say again what they said before
	// it (hello, ready, the power): a guest whose connection was made again
	// (a new port) is known to the host again, and nothing said on the old
	// one is lost: before, one phone chose its power while the other waited
	int mOwnPick = -1;                  ///< the own power sent (sendPick), -1: not yet
	bool mOwnReady = false;             ///< "ready" sent in the lobby
	std::string mOwnReadyText;
	int mStartPicks[2] = {-1, -1};      ///< host: the picks of the start sent (again on a late pick)
	unsigned mLastRepeat = 0;           ///< when the pre-match words went out again
	void repeatPreMatch();

	Role mRole = Role::HOST;
	Status mStatus = Status::CLOSED;
	std::string mError;
	std::unique_ptr<RakServer> mServer;
	std::unique_ptr<RakClient> mClient;
	bool mHasPeer = false;
	// the peer of the server (a PlayerID, kept as bytes to keep RakNet out of this header)
	unsigned int mPeerAddress = 0;
	unsigned short mPeerPort = 0;
	LanSettings mSettings;
	LanPlayer mMe, mRemote;

	void handleSteps(RakNet::BitStream& s);
	std::vector<Step> mOwnSteps, mRemoteSteps;
	int mPeerHas = 0;                   ///< own steps the other phone has confirmed
	int mPacketsOut = 0, mPacketsIn = 0;
	// guest: the address, the connection attempts
	std::string mHostIp;
	unsigned short mHostPort = 0;
	int mAttempts = 0;
	unsigned mConnectStart = 0;
	void connect();
	void sendTo(unsigned int address, unsigned short port, const void* data, int length);
	int mRemotePlayed = 0;
	uint8_t mMatchId = 0;               ///< steps of another match (before a rematch) are ignored
	unsigned mLastFlush = 0;
	uint32_t mEchoTime = 0;             ///< the other's last send time, sent back
	unsigned mEchoReceived = 0;         ///< ... when it arrived here (SDL ticks)
	float mRtt = -1.f, mRttPeak = -1.f;
	int mRemotePick = -1;
	bool mMatchStarted = false;
	bool mToss = false;
	// the own call of the coin toss, said again out of the ordered channel for
	// a while (a lost one left the other phone at the coin for good)
	unsigned mOwnTossAt = 0, mOwnTossLast = 0;
	unsigned char mOwnTossCall = 0, mOwnTossFace = 0;
	int mTossCall = 0, mTossFace = 0;
	std::vector<bool> mPauses;
	std::vector<bool> mPauseAsks;
	std::vector<std::pair<int, uint32_t>> mHostHashes, mOwnHashes;
	int mDesyncStep = -1;
	bool mRematchLocal = false, mRematchRemote = false, mRematchGo = false;
	std::deque<Snapshot> mSnapshotQueue;
	std::deque<ChatLine> mChat;
	bool mRemoteReady = false, mRemoteChatOff = false;

	Step mLatestRemoteStep;
	uint32_t mLatestRemoteInputSeq = 0;
	uint8_t mLatestRemotePowerSeq = 0;
	uint8_t mLastConsumedPowerSeq = 0;
	bool mHasRemoteInput = false;
	uint32_t mOwnInputSeq = 0;
	uint8_t mOwnPowerSeq = 0;

	// the trace of a test build (LanTrace): arrivals, sizes, statistics
	double mTraceSnapAt = -1.0, mTraceInputAt = -1.0;
	int mTraceSnapStep = -1;
	uint32_t mTraceInputSeq = 0;
	unsigned mTraceStatsAt = 0;
	int mTraceSentBytes = 0, mTraceSentMax = 0, mTraceSent = 0;   ///< host: snapshots sent since the last frame row
	int mTraceOverflow = 0;   ///< guest: snapshots dropped from the full queue
public:
	/// host: the snapshot bytes sent since the last call (count, total, largest)
	void takeTraceSent(int& count, int& bytes, int& largest)
	{
		count = mTraceSent; bytes = mTraceSentBytes; largest = mTraceSentMax;
		mTraceSent = mTraceSentBytes = mTraceSentMax = 0;
	}
	int traceOverflow() const { return mTraceOverflow; }
private:
	void traceStats();
	// host: the events of the last few steps, sent again with every snapshot
	// (a lost snapshot lost its hit sounds and effects); guest: the newest
	// step whose events were taken
	std::deque<std::pair<int, std::vector<MatchEvent>>> mRecentEvents;
	int mLastEventStep = -1;
	bool mMatchInfoNew = false;
	int mMatchInfoTime = 0;
	std::vector<int> mMatchInfoStats;
	bool mWifiHeld = false;   ///< this session keeps the Wi-Fi out of power save (Android)
	/// a snapshot into the queue (and the trace)
	void deliverSnapshot(Snapshot&& snap, unsigned length);
	/// test builds: BV_LANJITTER=<jitter ms>,<stalls per s>,<stall max ms> holds
	/// the snapshots back like a phone's Wi-Fi in power save (in order)
	void releaseJitter();
	struct HeldSnapshot { double at; Snapshot snap; unsigned length; };
	std::deque<HeldSnapshot> mJitterHold;
	// guest: arrival times of the recent snapshots (ms, step) for the buffer target
	std::deque<std::pair<double, int>> mArrivals;
	std::deque<float> mLateness;
	double mStepMsEst = 0.0;
	double mArrivalStart = 0.0;
	int mArrivalStartStep = 0;
	int mBufferTarget = 2;
	float mLateP95 = 0.f;
	int mLateCount = 0;
	void measureArrival(int step);
	double mJitterStallEnd = 0.0, mJitterLastAt = 0.0;
	float mJitterMs = -1.f, mJitterStallRate = 0.f, mJitterStallMax = 0.f, mJitterLoss = 0.f;
};

/*! \brief The diagnostic log of the LAN matches: connection, messages, and a
	line a second during a match (round trip, delay, waits, packets). Kept in
	memory (the last lines) and saved to lan_log.txt when a session ends, so
	the report of the last session survives a restart. Sent from the LAN
	screen with "send report" (the share sheet).
*/
namespace LanLog
{
	/// one line, with the time since the start of the app (and to logcat)
	void write(const std::string& line);
	template<typename... T>
	void log(const T&... parts)
	{
		std::ostringstream o;
		using expand = int[];
		(void)expand{0, ((void)(o << parts), 0)...};
		write(o.str());
	}
	/// the whole report: device, version, settings, the lines
	std::string report();
	/// to lan_log.txt
	void save();
}

struct DiscoveredHost
{
	std::string address;     ///< "ip:port"
	std::string name;        ///< host player name, or "" if older host
	std::string rules;       ///< rules name, or ""
	int points = 0;          ///< target score
	int gameFps = 75;        ///< game speed in fps
	bool abilities = false;  ///< abilities enabled
	bool serveBeta = false;  ///< advanced serve enabled
	bool tempo = false;      ///< rising tempo enabled
	int pingMs = -1;         ///< round trip latency in ms, or -1 if unknown
	unsigned lastSeen = 0;   ///< SDL ticks of last answer
};

/// finds the hosts of LAN matches in the network (a broadcast & subnet ping)
class LanFinder
{
public:
	LanFinder();
	~LanFinder();
	/// updates sockets and periodically pings; call every frame
	void update();
	/// re-triggers an immediate burst of discovery pings
	void rescan();
	/// clears currently discovered hosts and drains incoming packets
	void clearHosts();
	/// direct unicast ping to a specific address ("ip:port")
	void pingAddress(const std::string& address);
	/// the hosts that answered
	const std::vector<DiscoveredHost>& hosts() const { return mHosts; }
private:
	std::unique_ptr<RakClient> mPing;
	unsigned mLastPing = 0;
	unsigned mLastSweep = 0;
	unsigned mStartTime = 0;
	std::vector<DiscoveredHost> mHosts;
};
