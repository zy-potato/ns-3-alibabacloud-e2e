#ifndef RDMA_QUEUE_PAIR_H
#define RDMA_QUEUE_PAIR_H

#include <ns3/object.h>
#include <ns3/packet.h>
#include <ns3/ipv4-address.h>
#include <ns3/data-rate.h>
#include <ns3/event-id.h>
#include <ns3/custom-header.h>
#include <ns3/int-header.h>
#include <vector>
#include <deque>
#include <tuple>

namespace ns3 {

class RdmaQueuePair : public Object {
public:
	Time startTime;
	Ipv4Address sip, dip;
	uint16_t sport, dport;
	uint64_t m_size, m_init_size, m_tag;
	uint32_t m_src, m_dest;
	uint32_t m_cnp_count = 0; // CNPs received by this qp
	uint64_t snd_nxt, snd_una; // next seq to send, the highest unacked seq
	uint16_t m_pg;
	uint16_t m_ipid;
	uint32_t m_win; // bound of on-the-fly packets
	uint64_t m_baseRtt; // base RTT of this qp
	DataRate m_max_rate; // max rate
	bool m_var_win; // variable window size
	Time m_nextAvail;	//< Soonest time of next send
	uint32_t wp; // current window of packets
	uint32_t lastPktSize;
	// FIX-018: exact (fs) start of the last packet sent, and how far the exact end of the pacing gap lies past m_nextAvail
	int64_t m_txStartFs = 0;
	uint32_t m_txRemFs = 0;
	Callback<void> m_notifyAppFinish;
	Callback<void> m_notifyAppSent;
	// FIX-025: a qp carries one or more messages back to back (a persistent connection: RdmaHw::PostMessage
	// appends to a qp that still has unacknowledged data). m_msgs holds the messages not yet acknowledged, in
	// order; a packet never spans two messages. m_msgsSent / m_msgsDone count the messages whose last packet was
	// sent / that were acknowledged. m_cbMsgSize / m_cbMsgStart / m_cbQpDone describe the message a completion
	// callback is about (m_cbQpDone: the qp has no data left and is deleted after the callback).
	struct Msg {
		uint64_t end;	// sequence number after the message's last byte
		uint64_t size;
		Time start;		// when the message was posted
		Callback<void> notifyFinish;
	};
	std::deque<Msg> m_msgs;
	uint64_t m_msgsSent = 0, m_msgsDone = 0;
	uint64_t m_cbMsgSize = 0;
	Time m_cbMsgStart;
	bool m_cbQpDone = false;
	uint64_t MsgEnd(uint64_t seq); // end of the message that holds seq (m_size when none does)
	/******************************
	 * runtime states
	 *****************************/
	uint32_t nvls_enable;
	DataRate m_rate;	//< Current rate
	struct {
		DataRate m_targetRate;	//< Target rate
		EventId m_eventUpdateAlpha;
		double m_alpha;
		bool m_alpha_cnp_arrived; // indicate if CNP arrived in the last slot
		bool m_first_cnp; // indicate if the current CNP is the first CNP
		EventId m_eventDecreaseRate;
		bool m_decrease_cnp_arrived; // indicate if CNP arrived in the last slot
		uint32_t m_rpTimeStage;
		EventId m_rpTimer;
	} mlx;
	struct {
		uint64_t m_lastUpdateSeq;
		DataRate m_curRate;
		IntHop hop[IntHeader::maxHop];
		uint32_t keep[IntHeader::maxHop];
		uint32_t m_incStage;
		double m_lastGap;
		double u;
		struct {
			double u;
			DataRate Rc;
			uint32_t incStage;
		}hopState[IntHeader::maxHop];
	} hp;
	struct{
		uint64_t m_lastUpdateSeq;
		DataRate m_curRate;
		uint32_t m_incStage;
		uint64_t lastRtt;
		double rttDiff;
	} tmly;
	struct {  // Pronoia (CC_MODE 12): one measurement batch and the state carried between batches
		int64_t b0;            // send time of the packet before this batch (ns); before 0 for a flow started at 0
		uint64_t t_upd;        // time of the last rate update (ns)
		uint64_t una;          // snd_una when the previous ACK was handled
		uint64_t t_post;       // when a message was last posted to this QP while it had nothing left to send (ns)
		uint32_t n;            // ACKs in this batch
		uint64_t wire;         // bytes acknowledged in this batch, as sent on the wire (payload + headers)
		uint64_t x1, x2, a1;   // send time of the first and last packet, arrival of the first ACK (ns)
		double y1, y2;         // queueing delay of the first and last packet (ns)
		uint64_t t_dl;         // the wave's ideal end, start + B (wire) / C (pace cap M); 0: none (no prior, or a later message)
		std::deque<std::pair<uint64_t, uint64_t>> tx;  // packets in flight, in send order: (sequence number after the packet,
		                       // send time in ns); the sender keeps its send times (TIMELY 3.1, Swift 3.2), ACKs carry none
		double y_rev;          // reverse-path queueing of the latest ACK (ns), for the window
	} pn;
	// OSCAR (CC_MODE 13), ported from the authors' code (github.com/NASA-NJU/OSCAR, rocev2-oscar.cc/.h, GPL-2.0):
	// the rate ratio and the batched least-squares estimator (OscarBatchedEstimator) of one QP
	struct {
		std::deque<std::tuple<uint64_t, uint64_t, double>> tx;  // packets in flight: (sequence number after the packet,
		                       // send time ns, window ratio when sent); the sender keeps them (no header on the wire)
		double ratio;          // rate ratio (rate / line rate), in [MIN_RATE / C, 1]
		double sumX, sumY, sumXX, sumXY, sumR;  // the current window: send times, delays, window ratios
		uint32_t n;
		double tsUpdate, wndStart, wndEnd;      // window end time (0: no window open), first and last send time
		double k, avgDelay, avgR, oracleR;      // the last closed window's results
	} osc;
	// Swift (CC_MODE 14), ported from the Swift implementation in the same repository (rocev2-swift.cc/.h, GPL-2.0;
	// Google has published no code); cwnd on the wire in bytes, decreases at most once per RTT
	struct {
		std::deque<std::pair<uint64_t, uint64_t>> tx;  // packets in flight: (sequence number after the packet, send time ns)
		uint64_t cwnd;         // bytes (packets with headers)
		uint64_t canDecAt;     // ns: no decrease before this time
	} swf;
	struct{
		uint64_t m_lastUpdateSeq;
		uint32_t m_caState;
		uint64_t m_highSeq; // when to exit cwr
		double m_alpha;
		uint32_t m_ecnCnt;
		uint32_t m_batchSizeOfAlpha;
	} dctcp;
	struct{
		uint64_t m_lastUpdateSeq;
		DataRate m_curRate;
		uint32_t m_incStage;
	}hpccPint;

	/***********
	 * methods
	 **********/
	static TypeId GetTypeId (void);
	RdmaQueuePair(uint16_t pg, Ipv4Address _sip, Ipv4Address _dip, uint16_t _sport, uint16_t _dport);
	void SetSize(uint64_t size);
	void SetWin(uint32_t win);
	void SetBaseRtt(uint64_t baseRtt);
	void SetVarWin(bool v);
	void SetAppNotifyCallback(Callback<void> notifyAppFinish);
	void SetAppSentCallback(Callback<void> notifyAppSent);

	uint64_t GetBytesLeft();
	uint64_t GetInitialSize();
	uint32_t GetSrc();
	uint32_t GetDest();
	uint64_t GetTag();
	void SetTag(uint64_t tag);void SetSrc(uint32_t src);void SetDest(uint32_t dest);void SetInitialSize(uint64_t size);
	uint32_t GetHash(void);
	void Acknowledge(uint64_t ack);
	uint64_t GetOnTheFly();
	bool IsWinBound();
	uint64_t GetWin(); // window size calculated from m_rate
	bool IsFinished();
	uint64_t HpGetCurWin(); // window size calculated from hp.m_curRate, used by HPCC
};

class RdmaRxQueuePair : public Object { // Rx side queue pair
public:
	struct ECNAccount{
		uint16_t qIndex;
		uint8_t ecnbits;
		uint16_t qfb;
		uint16_t total;

		ECNAccount() { memset(this, 0, sizeof(ECNAccount));}
	};
	ECNAccount m_ecn_source;
	uint32_t sip, dip;
	uint16_t sport, dport;
	uint16_t m_ipid;
	uint64_t ReceiverNextExpectedSeq;
	Time m_nackTimer;
	int32_t m_milestone_rx;
	uint32_t m_lastNACK;
	EventId QcnTimerEvent; // if destroy this rxQp, remember to cancel this timer

	static TypeId GetTypeId (void);
	RdmaRxQueuePair();
	uint32_t GetHash(void);
};

class RdmaQueuePairGroup : public Object {
public:
	std::vector<Ptr<RdmaQueuePair> > m_qps;
	//std::vector<Ptr<RdmaRxQueuePair> > m_rxQps;

	static TypeId GetTypeId (void);
	RdmaQueuePairGroup(void);
	uint32_t GetN(void);
	Ptr<RdmaQueuePair> Get(uint32_t idx);
	Ptr<RdmaQueuePair> operator[](uint32_t idx);
	void AddQp(Ptr<RdmaQueuePair> qp);
	//void AddRxQp(Ptr<RdmaRxQueuePair> rxQp);
	void Clear(void);
};

}

#endif /* RDMA_QUEUE_PAIR_H */
