#ifndef RDMA_HW_H
#define RDMA_HW_H

#include <cstdio>
#include <ns3/rdma.h>
#include <ns3/rdma-queue-pair.h>
#include <ns3/node.h>
#include <ns3/custom-header.h>
#include <ns3/random-variable-stream.h>
#include "qbb-net-device.h"
#include <unordered_map>
#include <set>
#include <map>
#include <tuple>
#include "pint.h"

namespace ns3 {

struct RdmaInterfaceMgr{
	// The QbbDevice dev contains many qps in qpGrp
	Ptr<QbbNetDevice> dev;
	Ptr<RdmaQueuePairGroup> qpGrp;

	RdmaInterfaceMgr() : dev(NULL), qpGrp(NULL) {}
	RdmaInterfaceMgr(Ptr<QbbNetDevice> _dev){
		dev = _dev;
	}
};

class RdmaHw : public Object {
public:

	static TypeId GetTypeId (void);
	RdmaHw();

	Ptr<Node> m_node;
	DataRate m_minRate;		//< Min sending rate
	uint32_t m_mtu;
	uint32_t m_cc_mode;
	double m_nack_interval;
	uint32_t m_chunk;
	uint32_t m_ack_interval;
	bool m_backto0;
	bool m_var_win, m_fast_react;
	bool m_rateBound;
	// FIX-031: true (NIC_TOKEN_BUCKET 1, the default): a qp is paced by a token bucket holding one packet, so up to one
	// gap of the time a paced qp waits behind other qps' packets is made up; false: the next packet may start one gap
	// after the actual start of the last one (the original HPCC simulator), so that wait is lost
	static bool s_tokenBucket;
	uint32_t m_total_pause_times; 
	uint32_t m_paused_times;
	std::vector<RdmaInterfaceMgr> m_nic; // list of running nic controlled by this RdmaHw
	std::unordered_map<uint64_t, Ptr<RdmaQueuePair> > m_qpMap; // mapping from uint64_t to qp
	std::unordered_map<uint64_t, Ptr<RdmaRxQueuePair> > m_rxQpMap; // mapping from uint64_t to rx qp
	std::unordered_map<uint32_t, std::vector<int> > m_rtTable; // map from ip address (u32) to possible ECMP port (index of dev)
	std::unordered_map<uint32_t, std::vector<int> > m_rtTable_nxthop_nvswitch; // map from ip address (u32) to possible ECMP port (index of dev) connected to nvswitch
	uint32_t m_gpus_per_server; // uesed for routing; if src and dst in the same server, then communicate by nvswitch.
	uint32_t nvls_enable;
	std::set<uint32_t> nvswitch_set;

	// qp complete callback
	typedef Callback<void, Ptr<RdmaQueuePair> > QpCompleteCallback;
	QpCompleteCallback m_qpCompleteCallback;
    typedef Callback<void, Ptr<RdmaQueuePair> > SendCompleteCallback;
    SendCompleteCallback m_sendCompleteCallback;

    // for monitor
	std::vector<uint64_t> tx_bytes; // <port_id, tx_bytes>
	std::vector<uint64_t> last_tx_bytes; // last sampling value <port_id, tx_bytes>
	std::unordered_map<uint64_t, uint64_t> last_qp_rate; // last sampling value key of qp ---> sending rate
	void UpdateTxBytes(uint32_t port_id, uint64_t bytes);
	void PrintHostBW(FILE* bw_output, uint32_t bw_mon_interval);
	void ResetBwBaseline(); // bytes sent before this call are not reported
	void PrintQPRate(FILE* rate_output);
	FILE* m_cnp_output = nullptr; // cnp log: time_ns,src,dst,sport,dport,size_bytes,cnp_total

	// nvls
	void enable_nvls();
	void disable_nvls();
	void add_nvswitch(uint32_t nvswitch_id);

	void SetNode(Ptr<Node> node);
	void Setup(QpCompleteCallback cb,SendCompleteCallback send_cb); // setup shared data and callbacks with the QbbNetDevice
	static uint64_t GetQpKey(uint32_t dip, uint16_t sport, uint16_t pg); // get the lookup key for m_qpMap
	Ptr<RdmaQueuePair> GetQp(uint32_t dip, uint16_t sport, uint16_t pg); // get the qp
	uint32_t GetNicIdxOfQp(Ptr<RdmaQueuePair> qp); // get the NIC index of the qp
	uint32_t NicIdxFor(uint32_t src, uint32_t dest, uint16_t pg, Ipv4Address sip, Ipv4Address dip, uint16_t sport, uint16_t dport); // FIX-028: as GetNicIdxOfQp for a qp with these fields
	void AddQueuePair(uint32_t src, uint32_t dest, uint64_t tag, uint64_t size, uint16_t pg, Ipv4Address _sip, Ipv4Address _dip, uint16_t _sport, uint16_t _dport, uint32_t win, uint64_t baseRtt, Callback<void> notifyAppFinish, Callback<void> notifyAppSent, uint64_t prior = 0); // add a new qp (new send); prior: Pronoia's B (T5)
	void DeleteQueuePair(Ptr<RdmaQueuePair> qp);
	// FIX-025: post a message on the qp (dip, sport, pg): appended to it when it still has unacknowledged data
	// (a persistent connection keeps its sport, CC state and sequence numbers), otherwise a new qp as AddQueuePair
	// Pronoia (T5): prior = B of a collective message (0: none), from the frontend with PRONOIA_COLL_PRIOR 1, 2
	void PostMessage(uint32_t src, uint32_t dest, uint64_t size, uint16_t pg, Ipv4Address sip, Ipv4Address dip, uint16_t sport, uint16_t dport, uint32_t win, uint64_t baseRtt, Callback<void> notifyFinish, uint64_t prior = 0);

	Ptr<RdmaRxQueuePair> GetRxQp(uint32_t sip, uint32_t dip, uint16_t sport, uint16_t dport, uint16_t pg, bool create); // get a rxQp
	uint32_t GetNicIdxOfRxQp(Ptr<RdmaRxQueuePair> q); // get the NIC index of the rxQp
	void DeleteRxQp(uint32_t dip, uint16_t pg, uint16_t dport);

	int ReceiveUdp(Ptr<Packet> p, CustomHeader &ch);
	int ReceiveCnp(Ptr<Packet> p, CustomHeader &ch);
	int ReceiveAck(Ptr<Packet> p, CustomHeader &ch); // handle both ACK and NACK
	int Receive(Ptr<Packet> p, CustomHeader &ch); // callback function that the QbbNetDevice should use when receive packets. Only NIC can call this function. And do not call this upon PFC

	void PCIePause(uint32_t nic_idx, uint32_t qIndex);
	void PCIeResume(uint32_t nic_idx, uint32_t qIndex);
	void EnablePause();
	bool enable_pcie_pause; 

	void CheckandSendQCN(Ptr<RdmaRxQueuePair> q);
	int ReceiverCheckSeq(uint64_t seq, Ptr<RdmaRxQueuePair> q, uint32_t size);
	void AddHeader (Ptr<Packet> p, uint16_t protocolNumber);
	static uint16_t EtherToPpp (uint16_t protocol);

	void RecoverQueue(Ptr<RdmaQueuePair> qp);
	void QpComplete(Ptr<RdmaQueuePair> qp);
	void MsgComplete(Ptr<RdmaQueuePair> qp); // FIX-025: the front message is acknowledged and the qp has more
	void SetLinkDown(Ptr<QbbNetDevice> dev);

    int SendPacketComplete(Ptr<Packet> p, CustomHeader &ch);
    void SendComplete(Ptr<RdmaQueuePair> qp);

    // call this function after the NIC is setup
	void AddTableEntry(Ipv4Address &dstAddr, uint32_t intf_idx, bool is_nvswitch);
	void ClearTable();
	void RedistributeQp();

	Ptr<Packet> GetNxtPacket(Ptr<RdmaQueuePair> qp); // get next packet to send, inc snd_nxt
	void PktSent(Ptr<RdmaQueuePair> qp, Ptr<Packet> pkt, Time interframeGap);
	void UpdateNextAvail(Ptr<RdmaQueuePair> qp, Time interframeGap, uint32_t pkt_size);
	void ChangeRate(Ptr<RdmaQueuePair> qp, DataRate new_rate);
	/******************************
	 * Mellanox's version of DCQCN
	 *****************************/
	double m_g; //feedback weight
	double m_rateOnFirstCNP; // the fraction of line rate to set on first CNP
	bool m_EcnClampTgtRate;
	double m_rpgTimeReset;
	double m_rateDecreaseInterval;
	uint32_t m_rpgThreshold;
	double m_alpha_resume_interval;
	DataRate m_rai;		//< Rate of additive increase
	DataRate m_rhai;		//< Rate of hyper-additive increase

	// the Mellanox's version of alpha update:
	// every fixed time slot, update alpha.
	void UpdateAlphaMlx(Ptr<RdmaQueuePair> q);
	void ScheduleUpdateAlphaMlx(Ptr<RdmaQueuePair> q);

	// Mellanox's version of CNP receive
	void cnp_received_mlx(Ptr<RdmaQueuePair> q);

	// Mellanox's version of rate decrease
	// It checks every m_rateDecreaseInterval if CNP arrived (m_decrease_cnp_arrived).
	// If so, decrease rate, and reset all rate increase related things
	void CheckRateDecreaseMlx(Ptr<RdmaQueuePair> q);
	void ScheduleDecreaseRateMlx(Ptr<RdmaQueuePair> q, uint32_t delta);

	// Mellanox's version of rate increase
	void RateIncEventTimerMlx(Ptr<RdmaQueuePair> q);
	void RateIncEventMlx(Ptr<RdmaQueuePair> q);
	void FastRecoveryMlx(Ptr<RdmaQueuePair> q);
	void ActiveIncreaseMlx(Ptr<RdmaQueuePair> q);
	void HyperIncreaseMlx(Ptr<RdmaQueuePair> q);

	/***********************
	 * High Precision CC
	 ***********************/
	double m_targetUtil;
	double m_utilHigh;
	uint32_t m_miThresh;
	bool m_multipleRate;
	bool m_sampleFeedback; // only react to feedback every RTT, or qlen > 0
	void HandleAckHp(Ptr<RdmaQueuePair> qp, Ptr<Packet> p, CustomHeader &ch);
	void UpdateRateHp(Ptr<RdmaQueuePair> qp, Ptr<Packet> p, CustomHeader &ch, bool fast_react);
	void UpdateRateHpTest(Ptr<RdmaQueuePair> qp, Ptr<Packet> p, CustomHeader &ch, bool fast_react);
	void FastReactHp(Ptr<RdmaQueuePair> qp, Ptr<Packet> p, CustomHeader &ch);

	/**********************
	 * TIMELY
	 *********************/
	double m_tmly_alpha, m_tmly_beta;
	uint64_t m_tmly_TLow, m_tmly_THigh, m_tmly_minRtt;
	void HandleAckTimely(Ptr<RdmaQueuePair> qp, Ptr<Packet> p, CustomHeader &ch);
	void UpdateRateTimely(Ptr<RdmaQueuePair> qp, Ptr<Packet> p, CustomHeader &ch, bool us);
	void FastReactTimely(Ptr<RdmaQueuePair> qp, Ptr<Packet> p, CustomHeader &ch);

	/**********************
	 * DCTCP
	 *********************/
	DataRate m_dctcp_rai;
	void HandleAckDctcp(Ptr<RdmaQueuePair> qp, Ptr<Packet> p, CustomHeader &ch);

	/*********************
	 * Pronoia (CC_MODE 12)
	 ********************/
	// prior: (sip, dip, sport) -> B, the bytes of the flow's wave into its receiver (this flow included; N S when the
	// wave is N flows of S bytes); filled by the frontend before flows start
	static std::map<std::tuple<uint32_t, uint32_t, uint16_t>, uint64_t> s_pnPrior;
	uint32_t m_pn_kmin, m_pn_kmax;  // ECN thresholds of the receiver's switch port (bytes)
	double m_pn_pmax;
	static FILE *s_pnTrace;  // PRONOIA_TRACE 1: per-batch trace of the control law (pronoia_trace.txt), else null
	// PRONOIA_TRACE 2 also writes every ACK, flow start and post to pronoia_acks.txt with the ACK's reverse-path time
	// (receiver's ACK generation -> sender), for the batch-by-batch comparison with the reference implementation and
	// for the reverse delay; read only, nothing is written back into the simulation
	static FILE *s_pnAcks;
	// receiver time of each ACK for the trace when ACKs do not carry it (PRONOIA_TRACE 2 with PRONOIA_OWD 0); never
	// read by the control law
	static std::map<std::tuple<uint32_t, uint32_t, uint16_t, uint64_t>, uint64_t> s_pnAckGen;  // (sip, dip, sport, ACK seq) -> ACK sent
	static uint64_t s_pnNetRtt;  // the network's largest base RTT (ns; SimAI maxRtt), for PRONOIA_FAIR 25
	// PRONOIA_OWD 1 (default since T4): Pronoia measures the forward one-way queueing delay = receiver time - send time
	// - forward base delay of the host pair (s_pnFwdBase, from the topology like the base RTT). The receiver writes
	// the time each data packet reached it into the ACK (CustomHeader::ackCarriesRxTime, 4 B; clocks synchronized,
	// e.g. PTP); queueing on the ACK's way back no longer counts. 0: RTT - base RTT (as first designed)
	static uint32_t s_pnOwd;
	static std::map<std::pair<uint32_t, uint32_t>, uint64_t> s_pnFwdBase;  // (src node, dst node) -> ns
	// PRONOIA_COLL_PRIOR (T5): what a collective message's prior B does. 1: a message posted to an idle QP (one that had
	// sent everything) restarts it as a new flow at C S / B; 2: also the pace cap M per message (the wave's ideal end
	// t_dl, moved on by B / C for a message posted to a busy QP). 0: collective messages carry no prior
	static uint32_t s_pnColl;
	// PRONOIA_TX_TS (T5 A): 1 (default) the send time of an acknowledged packet comes from the sender's own record
	// (RdmaQueuePair::pn.tx; data packets carry no timestamp, 52 B of headers); 0 data packets also carry it (INT TS mode,
	// 60 B, ACK echoes it) and every ACK checks that the two are equal
	static uint32_t s_pnTxTs;
	// PRONOIA_WIN (T5 C1): 0 no window (default); 1 max(R (T0 + D), C T0) + R y_rev (OSCAR NSDI'26 Alg. 2 line 12, plus
	// the ACK's reverse queueing); 2 R (T0 + D) + R y_rev; 3 R T0 + R y_rev (HPCC's W = B T scaled by R / C)
	static uint32_t s_pnWin;
	// PRONOIA_ABL (T5 P1, PRONOIA_FAIR 34 only): ablation bits, each replaces one expression of M1 (PN_ABL_* in rdma-hw.cc)
	static uint32_t s_pnAbl;
	void PronoiaM1(Ptr<RdmaQueuePair> qp, uint64_t now, uint32_t hdr);   // M1's update of a closed batch
	double PronoiaTarget(double C);                       // D, the target queueing delay (ns)
	uint32_t PronoiaWin(Ptr<RdmaQueuePair> qp, double R); // the window at rate R (bytes; 0: none)
	void PronoiaFastDecrease(Ptr<RdmaQueuePair> qp, uint64_t now, uint64_t ts, double y, uint64_t wire, uint32_t hdr);
	uint32_t m_pn_wire;  // 1 (default): whole data-packet header in the measured rate; 0: the first patch's 48 B (12 B less)
	uint32_t m_pn_fair;  // fair-convergence candidates (Pronoia stage 3): 0 the law as designed, 1 (b), 2 (c)
	void HandleAckPronoia(Ptr<RdmaQueuePair> qp, Ptr<Packet> p, CustomHeader &ch);
	double PronoiaEcnCap(Ptr<RdmaQueuePair> qp, double f, double C);

	/*********************
	 * HPCC-PINT
	 ********************/
	uint32_t pint_smpl_thresh;
	Ptr<UniformRandomVariable> m_pintRng; // FIX-010: per-NIC RNG for PINT sampling
	void SetPintSmplThresh(double p);
	void SetPintStream(int64_t stream);
	void HandleAckHpPint(Ptr<RdmaQueuePair> qp, Ptr<Packet> p, CustomHeader &ch);
	void UpdateRateHpPint(Ptr<RdmaQueuePair> qp, Ptr<Packet> p, CustomHeader &ch, bool fast_react);
};

} /* namespace ns3 */

#endif /* RDMA_HW_H */
