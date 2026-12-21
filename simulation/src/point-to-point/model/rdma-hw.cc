#include <algorithm>
#include <ns3/simulator.h>
#include <ns3/simple-seq-ts-header.h>
#include <ns3/udp-header.h>
#include <ns3/ipv4-header.h>
#include "ns3/ppp-header.h"
#include "ns3/boolean.h"
#include "ns3/uinteger.h"
#include "ns3/double.h"
#include "ns3/data-rate.h"
#include "ns3/pointer.h"
#include "rdma-hw.h"
#include "ppp-header.h"
#include "qbb-header.h"
#include "cn-header.h"
#ifdef NS3_MTP
#include "ns3/mtp-interface.h"
#endif
#include <iostream>	// debug
#include <cmath>
#include <cstdio>
#include <mutex>
static std::mutex s_pnTraceMutex;  // Pronoia PRONOIA_TRACE files (MTP threads)

namespace ns3{

TypeId RdmaHw::GetTypeId (void)
{
	static TypeId tid = TypeId ("ns3::RdmaHw")
		.SetParent<Object> ()
		.AddAttribute("MinRate",
				"Minimum rate of a throttled flow",
				DataRateValue(DataRate("100Mb/s")),
				MakeDataRateAccessor(&RdmaHw::m_minRate),
				MakeDataRateChecker())
		.AddAttribute("PronoiaKmin", "ECN K_min of the receiver's switch port (bytes), for Pronoia",
				UintegerValue(0), MakeUintegerAccessor(&RdmaHw::m_pn_kmin), MakeUintegerChecker<uint32_t>())
		.AddAttribute("Mtu",
				"Mtu.",
				UintegerValue(1000),
				MakeUintegerAccessor(&RdmaHw::m_mtu),
				MakeUintegerChecker<uint32_t>())
		.AddAttribute ("CcMode",
				"which mode of DCQCN is running",
				UintegerValue(0),
				MakeUintegerAccessor(&RdmaHw::m_cc_mode),
				MakeUintegerChecker<uint32_t>())
		.AddAttribute("NACKGenerationInterval",
				"The NACK Generation interval",
				DoubleValue(500.0),
				MakeDoubleAccessor(&RdmaHw::m_nack_interval),
				MakeDoubleChecker<double>())
		.AddAttribute("L2ChunkSize",
				"Layer 2 chunk size. Disable chunk mode if equals to 0.",
				UintegerValue(0),
				MakeUintegerAccessor(&RdmaHw::m_chunk),
				MakeUintegerChecker<uint32_t>())
		.AddAttribute("L2AckInterval",
				"Layer 2 Ack intervals. Disable ack if equals to 0.",
				UintegerValue(0),
				MakeUintegerAccessor(&RdmaHw::m_ack_interval),
				MakeUintegerChecker<uint32_t>())
		.AddAttribute("L2BackToZero",
				"Layer 2 go back to zero transmission.",
				BooleanValue(false),
				MakeBooleanAccessor(&RdmaHw::m_backto0),
				MakeBooleanChecker())
		.AddAttribute("EwmaGain",
				"Control gain parameter which determines the level of rate decrease",
				DoubleValue(1.0 / 16),
				MakeDoubleAccessor(&RdmaHw::m_g),
				MakeDoubleChecker<double>())
		.AddAttribute ("RateOnFirstCnp",
				"the fraction of rate on first CNP",
				DoubleValue(1.0),
				MakeDoubleAccessor(&RdmaHw::m_rateOnFirstCNP),
				MakeDoubleChecker<double> ())
		.AddAttribute("ClampTargetRate",
				"Clamp target rate.",
				BooleanValue(false),
				MakeBooleanAccessor(&RdmaHw::m_EcnClampTgtRate),
				MakeBooleanChecker())
		.AddAttribute("RPTimer",
				"The rate increase timer at RP in microseconds",
				DoubleValue(1500.0),
				MakeDoubleAccessor(&RdmaHw::m_rpgTimeReset),
				MakeDoubleChecker<double>())
		.AddAttribute("RateDecreaseInterval",
				"The interval of rate decrease check",
				DoubleValue(4.0),
				MakeDoubleAccessor(&RdmaHw::m_rateDecreaseInterval),
				MakeDoubleChecker<double>())
		.AddAttribute("FastRecoveryTimes",
				"The rate increase timer at RP",
				UintegerValue(5),
				MakeUintegerAccessor(&RdmaHw::m_rpgThreshold),
				MakeUintegerChecker<uint32_t>())
		.AddAttribute("AlphaResumInterval",
				"The interval of resuming alpha",
				DoubleValue(55.0),
				MakeDoubleAccessor(&RdmaHw::m_alpha_resume_interval),
				MakeDoubleChecker<double>())
		.AddAttribute("RateAI",
				"Rate increment unit in AI period",
				DataRateValue(DataRate("5Mb/s")),
				MakeDataRateAccessor(&RdmaHw::m_rai),
				MakeDataRateChecker())
		.AddAttribute("RateHAI",
				"Rate increment unit in hyperactive AI period",
				DataRateValue(DataRate("50Mb/s")),
				MakeDataRateAccessor(&RdmaHw::m_rhai),
				MakeDataRateChecker())
		.AddAttribute("VarWin",
				"Use variable window size or not",
				BooleanValue(false),
				MakeBooleanAccessor(&RdmaHw::m_var_win),
				MakeBooleanChecker())
		.AddAttribute("FastReact",
				"Fast React to congestion feedback",
				BooleanValue(true),
				MakeBooleanAccessor(&RdmaHw::m_fast_react),
				MakeBooleanChecker())
		.AddAttribute("MiThresh",
				"Threshold of number of consecutive AI before MI",
				UintegerValue(5),
				MakeUintegerAccessor(&RdmaHw::m_miThresh),
				MakeUintegerChecker<uint32_t>())
		.AddAttribute("TargetUtil",
				"The Target Utilization of the bottleneck bandwidth, by default 95%",
				DoubleValue(0.95),
				MakeDoubleAccessor(&RdmaHw::m_targetUtil),
				MakeDoubleChecker<double>())
		.AddAttribute("UtilHigh",
				"The upper bound of Target Utilization of the bottleneck bandwidth, by default 98%",
				DoubleValue(0.98),
				MakeDoubleAccessor(&RdmaHw::m_utilHigh),
				MakeDoubleChecker<double>())
		.AddAttribute("RateBound",
				"Bound packet sending by rate, for test only",
				BooleanValue(true),
				MakeBooleanAccessor(&RdmaHw::m_rateBound),
				MakeBooleanChecker())
		.AddAttribute("MultiRate",
				"Maintain multiple rates in HPCC",
				BooleanValue(true),
				MakeBooleanAccessor(&RdmaHw::m_multipleRate),
				MakeBooleanChecker())
		.AddAttribute("SampleFeedback",
				"Whether sample feedback or not",
				BooleanValue(false),
				MakeBooleanAccessor(&RdmaHw::m_sampleFeedback),
				MakeBooleanChecker())
		.AddAttribute("TimelyAlpha",
				"Alpha of TIMELY",
				DoubleValue(0.875),
				MakeDoubleAccessor(&RdmaHw::m_tmly_alpha),
				MakeDoubleChecker<double>())
		.AddAttribute("TimelyBeta",
				"Beta of TIMELY",
				DoubleValue(0.8),
				MakeDoubleAccessor(&RdmaHw::m_tmly_beta),
				MakeDoubleChecker<double>())
		.AddAttribute("TimelyTLow",
				"TLow of TIMELY (ns)",
				UintegerValue(50000),
				MakeUintegerAccessor(&RdmaHw::m_tmly_TLow),
				MakeUintegerChecker<uint64_t>())
		.AddAttribute("TimelyTHigh",
				"THigh of TIMELY (ns)",
				UintegerValue(500000),
				MakeUintegerAccessor(&RdmaHw::m_tmly_THigh),
				MakeUintegerChecker<uint64_t>())
		.AddAttribute("TimelyMinRtt",
				"MinRtt of TIMELY (ns)",
				UintegerValue(20000),
				MakeUintegerAccessor(&RdmaHw::m_tmly_minRtt),
				MakeUintegerChecker<uint64_t>())
		.AddAttribute("DctcpRateAI",
				"DCTCP's Rate increment unit in AI period",
				DataRateValue(DataRate("1000Mb/s")),
				MakeDataRateAccessor(&RdmaHw::m_dctcp_rai),
				MakeDataRateChecker())
		.AddAttribute("PintSmplThresh",
				"PINT's sampling threshold in rand()%65536",
				UintegerValue(65536),
				MakeUintegerAccessor(&RdmaHw::pint_smpl_thresh),
				MakeUintegerChecker<uint32_t>())
		.AddAttribute("GPUsPerServer",
				"the number of gpus in a server, used for routing",
				UintegerValue(1),
				MakeUintegerAccessor(&RdmaHw::m_gpus_per_server),
				MakeUintegerChecker<uint32_t>())	
		.AddAttribute("TotalPauseTimes",
				"The number of pause times to simulate PFC pause due to PCIe",
				UintegerValue(0),
				MakeUintegerAccessor(&RdmaHw::m_total_pause_times),
				MakeUintegerChecker<uint64_t>())
		.AddAttribute("NVLS_enable",
				"NVLS enable info",
				UintegerValue(0),
				MakeUintegerAccessor(&RdmaHw::nvls_enable),
				MakeUintegerChecker<uint32_t>());
		;
	return tid;
}

RdmaHw::RdmaHw(){
	m_pintRng = CreateObject<UniformRandomVariable>();
}

void RdmaHw::enable_nvls() {
	nvls_enable = 1;
}

void RdmaHw::disable_nvls() {
	nvls_enable = 0;
}

void RdmaHw::add_nvswitch(uint32_t nvswitch_id) {
	nvswitch_set.insert(nvswitch_id);
}

void RdmaHw::SetNode(Ptr<Node> node){
	m_node = node;
}
void RdmaHw::Setup(QpCompleteCallback cb,SendCompleteCallback send_cb){
	tx_bytes.resize(m_nic.size());
	last_tx_bytes.resize(m_nic.size());
	for (uint32_t i = 0; i < m_nic.size(); i++){
		tx_bytes[i] = 0;
		last_tx_bytes[i] = 0;
		Ptr<QbbNetDevice> dev = m_nic[i].dev;
		if (dev == NULL)
			continue;
		// share data with NIC
		dev->m_rdmaEQ->m_qpGrp = m_nic[i].qpGrp;
		// setup callback
		dev->m_rdmaReceiveCb = MakeCallback(&RdmaHw::Receive, this);
        dev->m_rdmaSentCb = MakeCallback(&RdmaHw::SendPacketComplete, this);
        dev->m_rdmaLinkDownCb = MakeCallback(&RdmaHw::SetLinkDown, this);
		dev->m_rdmaPktSent = MakeCallback(&RdmaHw::PktSent, this);
		dev->m_rdmaUpdateTxBytes = MakeCallback(&RdmaHw::UpdateTxBytes, this);
		// config NIC
		dev->m_rdmaEQ->m_rdmaGetNxtPkt = MakeCallback(&RdmaHw::GetNxtPacket, this);
	}
	// setup qp complete callback
	m_qpCompleteCallback = cb;
    m_sendCompleteCallback = send_cb;
}
uint32_t ip_to_node_id(Ipv4Address ip) { return (ip.Get() >> 8) & 0xffff; }
uint32_t RdmaHw::GetNicIdxOfQp(Ptr<RdmaQueuePair> qp){
	uint32_t src = qp->m_src;
	uint32_t dst = qp->m_dest;
	if(src / m_gpus_per_server == dst / m_gpus_per_server || m_rtTable_nxthop_nvswitch.count(qp->dip.Get()) != 0){ // src and dst are in the same server, communicate through nvswitch
		auto &v = m_rtTable_nxthop_nvswitch[qp->dip.Get()];
		if (v.size() > 0){
			return v[qp->GetHash() % v.size()];
		}else{
			NS_ASSERT_MSG(false, "We assume at least one NIC is alive");
		}
	}else{ // src and dst don't in the same server, communicate through swicth
		auto &v = m_rtTable[qp->dip.Get()];
		if (v.size() > 0){
			return v[qp->GetHash() % v.size()];
		}else{
			NS_ASSERT_MSG(false, "We assume at least one NIC is alive");
		}
	}
}
uint32_t RdmaHw::NicIdxFor(uint32_t src, uint32_t dest, uint16_t pg, Ipv4Address sip, Ipv4Address dip, uint16_t sport, uint16_t dport){
	Ptr<RdmaQueuePair> qp = CreateObject<RdmaQueuePair>(pg, sip, dip, sport, dport);
	qp->SetSrc(src);
	qp->SetDest(dest);
	return GetNicIdxOfQp(qp);
}

uint64_t RdmaHw::GetQpKey(uint32_t dip, uint16_t sport, uint16_t pg){
	return ((uint64_t)dip << 32) | ((uint64_t)sport << 16) | (uint64_t)pg;
}
Ptr<RdmaQueuePair> RdmaHw::GetQp(uint32_t dip, uint16_t sport, uint16_t pg){
	uint64_t key = GetQpKey(dip, sport, pg);
	auto it = m_qpMap.find(key);
	if (it != m_qpMap.end())
		return it->second;
	return NULL;
}
void RdmaHw::AddQueuePair(uint32_t src, uint32_t dest, uint64_t tag, uint64_t size, uint16_t pg, Ipv4Address sip, Ipv4Address dip, uint16_t sport, uint16_t dport, uint32_t win, uint64_t baseRtt, Callback<void> notifyAppFinish, Callback<void> notifyAppSent, uint64_t prior){
	// create qp
	Ptr<RdmaQueuePair> qp = CreateObject<RdmaQueuePair>(pg, sip, dip, sport, dport);
	qp->SetSrc(src);
	qp->SetDest(dest);
	qp->SetTag(tag);
	qp->SetSize(size);
	qp->SetInitialSize(size);
	qp->SetWin(win);
	qp->SetBaseRtt(baseRtt);
	qp->SetVarWin(m_var_win);
	qp->SetAppNotifyCallback(notifyAppFinish);
	qp->SetAppSentCallback(notifyAppSent);
	qp->m_msgs.push_back({size, size, Simulator::Now(), notifyAppFinish}); // FIX-025
	// add qp
	uint32_t nic_idx = GetNicIdxOfQp(qp);

	// std::cout << "src is: " << src << ", dst is: " << dest <<  ", nic_idx: " << nic_idx << ", and the m_nic size is: " << m_nic.size() << std::endl;
	// Assign the qp to specific qbbnetdevice
	m_nic[nic_idx].qpGrp->AddQp(qp);
	uint64_t key = GetQpKey(dip.Get(), sport, pg);
	m_qpMap[key] = qp;
	last_qp_rate[key] = 0;

	// set init variables
	DataRate m_bps = m_nic[nic_idx].dev->GetDataRate();
	qp->m_rate = m_bps;
	qp->m_max_rate = m_bps;
	if (m_cc_mode == 1){
		qp->mlx.m_targetRate = m_bps;
	}else if (m_cc_mode == 3){
		qp->hp.m_curRate = m_bps;
		if (m_multipleRate){
			for (uint32_t i = 0; i < IntHeader::maxHop; i++)
				qp->hp.hopState[i].Rc = m_bps;
		}
	}else if (m_cc_mode == 7){
		qp->tmly.m_curRate = m_bps;
	}else if (m_cc_mode == 10){
		qp->hpccPint.m_curRate = m_bps;
	}else if (m_cc_mode == 13){
		// OSCAR: StartRateRatio 1.0 (authors' configs), window = ratio x base BDP (RoCEv2CongestionOps::SetRateRatio)
		qp->osc.tx.clear();
		qp->osc.sumX = qp->osc.sumY = qp->osc.sumXX = qp->osc.sumXY = qp->osc.sumR = 0;
		qp->osc.n = 0;
		qp->osc.tsUpdate = qp->osc.wndStart = qp->osc.wndEnd = 0;
		qp->osc.k = qp->osc.avgDelay = qp->osc.avgR = qp->osc.oracleR = 0;
		OscarSetRatio(qp, 1.0, true);
	}else if (m_cc_mode == 14){
		// Swift: StartRateRatio 1.0, cwnd = base BDP (RoCEv2Swift::SetReady -> RoCEv2CongestionOps::SetRateRatio)
		qp->swf.tx.clear();
		qp->swf.canDecAt = 0;
		qp->swf.cwnd = (uint64_t)(m_bps.GetBitRate() / 8 * (baseRtt * 1e-9));
		SwiftSetCwnd(qp, qp->swf.cwnd);
	}else if (m_cc_mode == 12){
		// Pronoia: start at this flow's share of the wave's bytes into the receiver, C S / B (C / N for N equal flows),
		// so that the whole wave ends together at B / C; B = S (line rate) when the frontend gave no prior. B of an
		// injected flow from the frontend's table, of a collective message from the argument (T5)
		auto it = s_pnPrior.find(std::make_tuple(sip.Get(), dip.Get(), sport));
		uint64_t b = prior ? prior : (it == s_pnPrior.end() ? 0 : it->second);
		double S = (double)size, B = b < size ? S : (double)b;
		double R0 = std::min((double)m_bps.GetBitRate(), std::max((double)m_minRate.GetBitRate(), m_bps.GetBitRate() / (B / S)));
		qp->m_rate = DataRate((uint64_t)R0);
		uint64_t now = Simulator::Now().GetTimeStep();
		uint32_t hdr = CustomHeader::GetStaticWholeHeaderSize();  // 52 B per data packet
		uint64_t gap = (uint64_t)((m_mtu + hdr) * 8e9 / qp->m_rate.GetBitRate());
		qp->pn.b0 = (int64_t)now - (int64_t)gap;  // the batch reference is one pacing gap before the first packet (signed:
		                                          // a flow started at 0 has it before 0, so that its first r is not n / (n - 1) high)
		qp->pn.t_upd = now;
		qp->pn.una = qp->snd_una;
		qp->pn.t_post = 0;
		qp->pn.n = 0;
		qp->pn.wire = 0;
		qp->pn.y_rev = 0;
		qp->m_win = PronoiaWin(qp, R0);  // the window at the start rate
		// the wave's ideal end (Varys MADD: every flow of the wave ends at B / C), on the wire: B + its packets' headers
		qp->pn.t_dl = now + (uint64_t)((B + std::ceil(B / m_mtu) * hdr) * 8e9 / m_bps.GetBitRate());
		if (prior && s_pnColl == 1)  // PRONOIA_COLL_PRIOR 1: no pace cap for collective messages
			qp->pn.t_dl = 0;
		if (s_pnAcks){  // PRONOIA_TRACE 2: flow start (rate, batch reference, C, base RTT, wave end, forward base delay, S, B)
			std::lock_guard<std::mutex> lk(s_pnTraceMutex);
			fprintf(s_pnAcks, "S %lu %u %u %u %.17g %ld %lu %lu %lu %lu %lu %lu\n", now, m_node->GetId(), dip.Get(), sport, (double)qp->m_rate.GetBitRate(),
				qp->pn.b0, m_bps.GetBitRate(), baseRtt, qp->pn.t_dl, s_pnFwdBase.at(std::make_pair(src, dest)), size, b);
		}
	}
	// NVLS settings
	if(nvls_enable == 1) qp->nvls_enable = 1;
	else qp->nvls_enable = 0;
	// Notify Nic
	m_nic[nic_idx].dev->NewQp(qp);
}

void RdmaHw::DeleteQueuePair(Ptr<RdmaQueuePair> qp){
	// remove qp from the m_qpMap
	uint64_t key = GetQpKey(qp->dip.Get(), qp->sport, qp->m_pg);
	m_qpMap.erase(key);
	last_qp_rate.erase(key);
}

void RdmaHw::PostMessage(uint32_t src, uint32_t dest, uint64_t size, uint16_t pg, Ipv4Address sip, Ipv4Address dip, uint16_t sport, uint16_t dport, uint32_t win, uint64_t baseRtt, Callback<void> notifyFinish, uint64_t prior){
	Ptr<RdmaQueuePair> qp = GetQp(dip.Get(), sport, pg);
	if (qp == NULL){
		AddQueuePair(src, dest, 0, size, pg, sip, dip, sport, dport, win, baseRtt, notifyFinish, MakeNullCallback<void>(), prior);
		return;
	}
	// a qp in m_qpMap has unacknowledged data, so it is still in its NIC's qp group
	NS_ASSERT(!qp->IsFinished() && qp->m_src == src && qp->m_dest == dest);
	if (m_cc_mode == 12){
		uint64_t now = Simulator::Now().GetTimeStep();
		bool idle = qp->snd_nxt >= qp->m_size;         // Pronoia: the QP had nothing left to send
		if (prior > size){                             // T5: a collective message with its prior B > S (PRONOIA_COLL_PRIOR
		                                               // 1, 2); B = S as without a prior (fix plan B: the QP keeps its
		                                               // 5-tuple, its ECMP path, and what the loop learnt about it)
			double C = qp->m_max_rate.GetBitRate(), S = (double)size, B = (double)prior;
			uint32_t hdr0 = CustomHeader::GetStaticWholeHeaderSize();
			uint64_t wave = (uint64_t)((B + std::ceil(B / m_mtu) * hdr0) * 8e9 / C);   // B on the wire / C
			if (idle){  // the prior holds per message: restart as a new flow at C S / B with a fresh batch (the ECN EWMA
			            // kept); the rate the loop had learnt belongs to the previous step's traffic
				double R0 = std::min(C, std::max((double)m_minRate.GetBitRate(), C / (B / S)));
				ChangeRate(qp, DataRate((uint64_t)R0));
				uint64_t gap = (uint64_t)((m_mtu + hdr0) * 8e9 / qp->m_rate.GetBitRate());
				qp->pn.b0 = (int64_t)now - (int64_t)gap;
				qp->pn.t_upd = now;
				qp->pn.t_post = now;                   // the send pause before it: as for any post to an idle QP
				qp->pn.n = 0;
				qp->pn.wire = 0;
				qp->m_win = PronoiaWin(qp, R0);
				qp->pn.t_dl = s_pnColl == 2 ? now + wave : 0;
			}else       // a busy QP: the closed loop goes on; with M (2) its messages end end to end, each at its wave's pace
				qp->pn.t_dl = s_pnColl == 2 ? std::max(qp->pn.t_dl, now) + wave : 0;
		}else{
			qp->pn.t_dl = 0;                           // Pronoia 29: the wave deadline belongs to the first message only
			if (idle)
				qp->pn.t_post = now;
		}
		if (s_pnAcks){  // PRONOIA_TRACE 2: every post to an existing QP (idle, S, B, then rate, batch reference, wave end)
			std::lock_guard<std::mutex> lk(s_pnTraceMutex);
			fprintf(s_pnAcks, "P %lu %u %u %u %d %lu %lu %.17g %ld %lu\n", now, m_node->GetId(), qp->dip.Get(), qp->sport,
				idle ? 1 : 0, size, prior, (double)qp->m_rate.GetBitRate(), qp->pn.b0, qp->pn.t_dl);
		}
	}
	qp->m_size += size;
	qp->m_init_size += size;
	qp->m_msgs.push_back({qp->m_size, size, Simulator::Now(), notifyFinish});
	uint32_t nic_idx = GetNicIdxOfQp(qp);
	if (qp->nvls_enable == 1 && m_node->GetNodeType() == 2)
		m_nic[nic_idx].dev->SwitchAsHostSend();
	else
		m_nic[nic_idx].dev->TriggerTransmit();
}

Ptr<RdmaRxQueuePair> RdmaHw::GetRxQp(uint32_t sip, uint32_t dip, uint16_t sport, uint16_t dport, uint16_t pg, bool create){
    uint64_t key = ((uint64_t)dip << 32) | ((uint64_t)pg << 16) | (uint64_t)dport;
    #ifdef NS3_MTP
    MtpInterface::explicitCriticalSection cs;
    #endif
    auto it = m_rxQpMap.find(key);
    if (it != m_rxQpMap.end()){
        #ifdef NS3_MTP
        cs.ExitSection();
        #endif
        return it->second;
    }
    if (create){
        // create new rx qp
        Ptr<RdmaRxQueuePair> q = CreateObject<RdmaRxQueuePair>();
        // init the qp
        q->sip = sip;
        q->dip = dip;
        q->sport = sport;
        q->dport = dport;
        q->m_ecn_source.qIndex = pg;
        // store in map
        m_rxQpMap[key] = q;
        #ifdef NS3_MTP
        cs.ExitSection();
        #endif
        return q;
    }
    #ifdef NS3_MTP
    cs.ExitSection();
    #endif
    return NULL;
}

uint32_t RdmaHw::GetNicIdxOfRxQp(Ptr<RdmaRxQueuePair> q){
	// BUG就出现在这里了，首先要判断m_rtTable[q->dip]是否存在，若不存在就去判断m_rtTable_nxthop_nvswitch是否存在，如果都不存在，那么就输出错误
	// auto &v = m_rtTable[q->dip];

	if(m_rtTable.count(q->dip) != 0) {
		auto &v = m_rtTable[q->dip];
		if(v.size() > 0)
			return v[q->GetHash() % v.size()];
		else 
			NS_ASSERT_MSG(false, "We assume at least one NIC is alive");
	} else if(m_rtTable_nxthop_nvswitch.count(q->dip) != 0) {
		auto &v = m_rtTable_nxthop_nvswitch[q->dip];
		if(v.size() > 0)
			return v[q->GetHash() % v.size()];
		else 
			NS_ASSERT_MSG(false, "We assume at least one NIC is alive");
	} else {
		NS_ASSERT_MSG(false, "We assume at least one NIC is alive");
	}
	NS_ASSERT_MSG(false, "We assume at least one NIC is alive");
	
}
void RdmaHw::DeleteRxQp(uint32_t dip, uint16_t pg, uint16_t dport){
	uint64_t key = ((uint64_t)dip << 32) | ((uint64_t)pg << 16) | (uint64_t)dport;
	m_rxQpMap.erase(key);
}

int RdmaHw::SendPacketComplete(Ptr<Packet> p, CustomHeader &ch)
{
	if (ch.l3Prot != 0x11) // FIX-025: data packets only
		return 0;
	uint16_t qIndex = ch.udp.pg;
	uint16_t port = ch.udp.sport;
	uint64_t seq = ch.udp.seq;
	Ptr<RdmaQueuePair> qp = GetQp(ch.dip, port, qIndex);
	if (qp == NULL)
	{
		return 0;
	}
	// FIX-025: a message is sent when its last packet leaves the NIC (it was: when any packet under 9000 B did,
	// i.e. the first packet once the payload is 4096 B). Packets of one message start at its first byte and
	// carry m_mtu bytes except the last, so the last one is the packet with seq + m_mtu >= end. A packet sent
	// again after a NACK belongs to a message that was already reported and fails seq >= start.
	if (qp->m_msgsSent >= qp->m_msgsDone + qp->m_msgs.size())
		return 0;
	const RdmaQueuePair::Msg &m = qp->m_msgs[qp->m_msgsSent - qp->m_msgsDone];
	if (seq < m.end - m.size || seq + m_mtu < m.end)
		return 0;
	qp->m_msgsSent++;
	qp->m_cbMsgSize = m.size;
	qp->m_cbMsgStart = m.start;
	SendComplete(qp);
	// FIX(plan06): C4 returns explicitly after SendComplete to avoid undefined
	// behavior at the stack-trace exit path / C4 在 gdb 栈显示的退出路径上显式返回，避免非 void 函数未返回的未定义行为。
	return 0;
}

void RdmaHw::SendComplete(Ptr<RdmaQueuePair> qp)
{
	NS_ASSERT(!m_sendCompleteCallback.IsNull());

	m_sendCompleteCallback(qp);
}

int RdmaHw::ReceiveUdp(Ptr<Packet> p, CustomHeader &ch){
	uint8_t ecnbits = ch.GetIpv4EcnBits();
	
	uint32_t payload_size = p->GetSize() - ch.GetSerializedSize();
	// TODO find corresponding rx queue pair
	Ptr<RdmaRxQueuePair> rxQp = GetRxQp(ch.dip, ch.sip, ch.udp.dport, ch.udp.sport, ch.udp.pg, true);
	if (ecnbits != 0){
		rxQp->m_ecn_source.ecnbits |= ecnbits;
		rxQp->m_ecn_source.qfb++;
	}
	rxQp->m_ecn_source.total++;
	rxQp->m_milestone_rx = m_ack_interval;

	int x = ReceiverCheckSeq(ch.udp.seq, rxQp, payload_size);
	if (x == 1 || x == 2){ //generate ACK or NACK
		qbbHeader seqh;
		seqh.SetSeq(rxQp->ReceiverNextExpectedSeq);
		seqh.SetPG(ch.udp.pg);
		seqh.SetSport(ch.udp.dport);
		seqh.SetDport(ch.udp.sport);
		seqh.SetIntHeader(ch.udp.ih);
		if (CustomHeader::ackCarriesRxTime)  // Pronoia one-way delay: when the data packet reached the receiver
			seqh.SetRxTime((uint32_t)Simulator::Now().GetTimeStep());
		if (ecnbits)
			seqh.SetCnp();

		Ptr<Packet> newp = Create<Packet>(std::max(60-14-20-(int)seqh.GetSerializedSize(), 0));
		newp->AddHeader(seqh);

		Ipv4Header head;	// Prepare IPv4 header
		head.SetDestination(Ipv4Address(ch.sip));
		head.SetSource(Ipv4Address(ch.dip));
		head.SetProtocol(x == 1 ? 0xFC : 0xFD); //ack=0xFC nack=0xFD
		head.SetTtl(64);
		head.SetPayloadSize(newp->GetSize());
		head.SetIdentification(rxQp->m_ipid++);
		// GPU receives the packet and generate ACK with NVLS tag
		if(ch.m_tos == 4) head.SetTos(4);

		newp->AddHeader(head);
		AddHeader(newp, 0x800);	// Attach PPP header
		uint32_t sip = ch.sip;
		uint32_t sid = (sip >> 8) & 0xffff;
		uint32_t dip = ch.dip;
		uint32_t did = (dip >> 8) & 0xffff;
		// send
		uint32_t nic_idx = GetNicIdxOfRxQp(rxQp);
		m_nic[nic_idx].dev->RdmaEnqueueHighPrioQ(newp);
		// 发送给目标 NVSwitch 的报文
		if(did == m_node->GetId() && m_node->GetNodeType() == 2 && ch.m_tos == 4) m_nic[nic_idx].dev->SwitchAsHostSend();
		else m_nic[nic_idx].dev->TriggerTransmit();
	}
	return 0;
}

int RdmaHw::ReceiveCnp(Ptr<Packet> p, CustomHeader &ch){
	// QCN on NIC
	// This is a Congestion signal
	// Then, extract data from the congestion packet.
	// We assume, without verify, the packet is destinated to me
	uint32_t qIndex = ch.cnp.qIndex;
	if (qIndex == 1){		//DCTCP
		return 0;
	}
	uint16_t udpport = ch.cnp.fid; // corresponds to the sport
	uint8_t ecnbits = ch.cnp.ecnBits;
	uint16_t qfb = ch.cnp.qfb;
	uint16_t total = ch.cnp.total;

	uint32_t i;
	// get qp
	Ptr<RdmaQueuePair> qp = GetQp(ch.sip, udpport, qIndex);
	if (qp == NULL)
		std::cout << "ERROR: QCN NIC cannot find the flow\n";
	// get nic
	uint32_t nic_idx = GetNicIdxOfQp(qp);
	Ptr<QbbNetDevice> dev = m_nic[nic_idx].dev;

	if (qp->m_rate == 0)			//lazy initialization	
	{
		qp->m_rate = dev->GetDataRate();
		if (m_cc_mode == 1){
			qp->mlx.m_targetRate = dev->GetDataRate();
		}else if (m_cc_mode == 3){
			qp->hp.m_curRate = dev->GetDataRate();
			if (m_multipleRate){
				for (uint32_t i = 0; i < IntHeader::maxHop; i++)
					qp->hp.hopState[i].Rc = dev->GetDataRate();
			}
		}else if (m_cc_mode == 7){
			qp->tmly.m_curRate = dev->GetDataRate();
		}else if (m_cc_mode == 10){
			qp->hpccPint.m_curRate = dev->GetDataRate();
		}
	}
	return 0;
}

int RdmaHw::ReceiveAck(Ptr<Packet> p, CustomHeader &ch){
	uint16_t qIndex = ch.ack.pg;
	uint16_t port = ch.ack.dport;
	uint64_t seq = ch.ack.seq;
	uint8_t cnp = (ch.ack.flags >> qbbHeader::FLAG_CNP) & 1;


	int i;
	Ptr<RdmaQueuePair> qp = GetQp(ch.sip, port, qIndex);
	if (qp == NULL){
		return 0;
	}

	uint32_t nic_idx = GetNicIdxOfQp(qp);
	Ptr<QbbNetDevice> dev = m_nic[nic_idx].dev;
	if (m_ack_interval == 0)
		std::cout << "ERROR: shouldn't receive ack\n";
	else {
		if (!m_backto0){
			qp->Acknowledge(seq);
		}else {
			uint64_t goback_seq = seq / m_chunk * m_chunk;
			qp->Acknowledge(goback_seq);
		}
		// FIX-025: messages that are acknowledged while the qp still has data; the last one completes the qp
		while (qp->m_msgs.size() > 1 && qp->snd_una >= qp->m_msgs.front().end)
			MsgComplete(qp);
		if (qp->IsFinished()){
			QpComplete(qp);
		}
	}
	if (ch.l3Prot == 0xFD) // NACK
		RecoverQueue(qp);

	// handle cnp
	if (cnp){
		// counted on the qp: the ack that completes a qp can carry a CNP, and the qp has left m_qpMap by then
		qp->m_cnp_count++;
		if(m_cnp_output != nullptr){
			// one row per CNP: a sampled counter would lose the CNPs received just before a qp finishes
			fprintf(m_cnp_output, "%lu,%u,%u,%u,%u,%lu,%u\n", Simulator::Now().GetTimeStep(), qp->m_src, qp->m_dest, qp->sport, qp->dport, qp->m_size, qp->m_cnp_count);
			fflush(m_cnp_output);
		}
		if (m_cc_mode == 1){ // mlx version
			cnp_received_mlx(qp);
		} 
	}

	if (m_cc_mode == 3){
		HandleAckHp(qp, p, ch);
	}else if (m_cc_mode == 7){
		HandleAckTimely(qp, p, ch);
	}else if (m_cc_mode == 8){
		HandleAckDctcp(qp, p, ch);
	}else if (m_cc_mode == 10){
		HandleAckHpPint(qp, p, ch);
	}else if (m_cc_mode == 12){
		HandleAckPronoia(qp, p, ch);
	}else if (m_cc_mode == 13){
		HandleAckOscar(qp, p, ch);
	}else if (m_cc_mode == 14){
		HandleAckSwift(qp, p, ch);
	}
	uint32_t sip = ch.sip;
	uint32_t sid = (sip >> 8) & 0xffff;
	uint32_t dip = ch.dip;
	uint32_t did = (dip >> 8) & 0xffff;
	// ACK may advance the on-the-fly window, allowing more packets to send
	if(did == m_node->GetId() && m_node->GetNodeType() == 2) m_nic[nic_idx].dev->SwitchAsHostSend();
	else m_nic[nic_idx].dev->TriggerTransmit();
	//std:://cout << "ack triggere transmitted\n";
	return 0;
}

int RdmaHw::Receive(Ptr<Packet> p, CustomHeader &ch){
	if (ch.l3Prot == 0x11){ // UDP
		ReceiveUdp(p, ch);
	}else if (ch.l3Prot == 0xFF){ // CNP
		ReceiveCnp(p, ch);
	}else if (ch.l3Prot == 0xFD){ // NACK
		ReceiveAck(p, ch);
	}else if (ch.l3Prot == 0xFC){ // ACK
		ReceiveAck(p, ch);
	}
	return 0;
}

int RdmaHw::ReceiverCheckSeq(uint64_t seq, Ptr<RdmaRxQueuePair> q, uint32_t size){
	uint64_t expected = q->ReceiverNextExpectedSeq;
	if (seq == expected){
		q->ReceiverNextExpectedSeq = expected + size;
		if (q->ReceiverNextExpectedSeq >= q->m_milestone_rx){
			q->m_milestone_rx += m_ack_interval;
			return 1; //Generate ACK
		}else if (q->ReceiverNextExpectedSeq % m_chunk == 0){
			return 1;
		}else {
			return 5;
		}
	} else if (seq > expected) {
		// Generate NACK
		if (Simulator::Now() >= q->m_nackTimer || q->m_lastNACK != expected){
			q->m_nackTimer = Simulator::Now() + MicroSeconds(m_nack_interval);
			q->m_lastNACK = expected;
			if (m_backto0){
				q->ReceiverNextExpectedSeq = q->ReceiverNextExpectedSeq / m_chunk*m_chunk;
			}
			return 2;
		}else
			return 4;
	}else {
		// Duplicate. 
		return 3;
	}
}
void RdmaHw::AddHeader (Ptr<Packet> p, uint16_t protocolNumber){
	PppHeader ppp;
	ppp.SetProtocol (EtherToPpp (protocolNumber));
	p->AddHeader (ppp);
}
uint16_t RdmaHw::EtherToPpp (uint16_t proto){
	switch(proto){
		case 0x0800: return 0x0021;   //IPv4
		case 0x86DD: return 0x0057;   //IPv6
		default: NS_ASSERT_MSG (false, "PPP Protocol number not defined!");
	}
	return 0;
}

void RdmaHw::RecoverQueue(Ptr<RdmaQueuePair> qp){
	qp->snd_nxt = qp->snd_una;
	if (m_cc_mode == 12)  // Pronoia: the packets go again and are recorded again when sent
		qp->pn.tx.clear();
	else if (m_cc_mode == 13)
		qp->osc.tx.clear();
	else if (m_cc_mode == 14)
		qp->swf.tx.clear();
}

void RdmaHw::QpComplete(Ptr<RdmaQueuePair> qp){
	NS_ASSERT(!m_qpCompleteCallback.IsNull());
	if (m_cc_mode == 1){
		Simulator::Cancel(qp->mlx.m_eventUpdateAlpha);
		Simulator::Cancel(qp->mlx.m_eventDecreaseRate);
		Simulator::Cancel(qp->mlx.m_rpTimer);
	}

	// FIX-025: the qp's last message
	NS_ASSERT(qp->m_msgs.size() == 1);
	RdmaQueuePair::Msg m = qp->m_msgs.front();
	qp->m_msgs.pop_front();
	qp->m_msgsDone++;
	qp->m_cbMsgSize = m.size;
	qp->m_cbMsgStart = m.start;
	qp->m_cbQpDone = true;

	// This callback will log info
	// It may also delete the rxQp on the receiver
	m_qpCompleteCallback(qp);

	if (!m.notifyFinish.IsNull())
		m.notifyFinish();

	// delete the qp
	DeleteQueuePair(qp);
}

void RdmaHw::MsgComplete(Ptr<RdmaQueuePair> qp){
	RdmaQueuePair::Msg m = qp->m_msgs.front();
	qp->m_msgs.pop_front();
	qp->m_msgsDone++;
	qp->m_cbMsgSize = m.size;
	qp->m_cbMsgStart = m.start;
	qp->m_cbQpDone = false;
	m_qpCompleteCallback(qp);
	if (!m.notifyFinish.IsNull())
		m.notifyFinish();
}

void RdmaHw::SetLinkDown(Ptr<QbbNetDevice> dev){
	printf("RdmaHw: node:%u a link down\n", m_node->GetId());
}

void RdmaHw::AddTableEntry(Ipv4Address &dstAddr, uint32_t intf_idx, bool is_nvswitch){
	uint32_t dip = dstAddr.Get();
	if(is_nvswitch == false)
		m_rtTable[dip].push_back(intf_idx);
	else {
		m_rtTable_nxthop_nvswitch[dip].push_back(intf_idx);
	}
}

void RdmaHw::ClearTable(){
	m_rtTable.clear();
	m_rtTable_nxthop_nvswitch.clear();
}

void RdmaHw::RedistributeQp(){
	// clear old qpGrp
	for (uint32_t i = 0; i < m_nic.size(); i++){
		if (m_nic[i].dev == NULL)
			continue;
		m_nic[i].qpGrp->Clear();
	}

	// redistribute qp
	for (auto &it : m_qpMap){
		Ptr<RdmaQueuePair> qp = it.second;
		uint32_t nic_idx = GetNicIdxOfQp(qp);
		m_nic[nic_idx].qpGrp->AddQp(qp);
		// Notify Nic
		m_nic[nic_idx].dev->ReassignedQp(qp);
	}
}

Ptr<Packet> RdmaHw::GetNxtPacket(Ptr<RdmaQueuePair> qp){
	uint64_t payload_size = qp->MsgEnd(qp->snd_nxt) - qp->snd_nxt; // FIX-025: the bytes left of the current message
	if ((uint64_t)m_mtu < payload_size)
		payload_size = m_mtu;
	Ptr<Packet> p = Create<Packet> ((uint32_t)payload_size);
	// add SimpleSeqTsHeader
	SimpleSeqTsHeader seqTs;
	seqTs.SetSeq (qp->snd_nxt);
	seqTs.SetPG (qp->m_pg);
	p->AddHeader (seqTs);
	// add udp header
	UdpHeader udpHeader;
	udpHeader.SetDestinationPort (qp->dport);
	udpHeader.SetSourcePort (qp->sport);
	p->AddHeader (udpHeader);
	// add ipv4 header
	Ipv4Header ipHeader;
	ipHeader.SetSource (qp->sip);
	ipHeader.SetDestination (qp->dip);
	ipHeader.SetProtocol (0x11);
	ipHeader.SetPayloadSize (p->GetSize());
	ipHeader.SetTtl (64);
	// nvls <-> ToS, ToS = 1 -> NVLS enable
	if(qp->nvls_enable == 1) ipHeader.SetTos (4);
	else ipHeader.SetTos (0);
	ipHeader.SetIdentification (qp->m_ipid);
	p->AddHeader(ipHeader);
	// add ppp header
	PppHeader ppp;
	ppp.SetProtocol (0x0021); // EtherToPpp(0x800), see point-to-point-net-device.cc
	p->AddHeader (ppp);

	// update state
	if (m_cc_mode == 12)  // Pronoia: the sender records the send time (the moment SimpleSeqTsHeader stamps ih.ts)
		qp->pn.tx.emplace_back(qp->snd_nxt + payload_size, Simulator::Now().GetTimeStep());
	else if (m_cc_mode == 13){  // OSCAR UpdateStateSend: send time and WindowRatio() = packets in flight (this one included,
		// DcbTxBuffer::InflightPkts) / target BDP in packets ((base RTT + target queue) x C / packet size)
		double C = qp->m_max_rate.GetBitRate(), pkt = m_mtu + CustomHeader::GetStaticWholeHeaderSize();
		double inflight = std::ceil((double)(qp->snd_nxt + payload_size - qp->snd_una) / m_mtu);
		double wr = inflight / (1.5 * qp->m_baseRtt * 1e-9 * C / 8 / pkt);
		qp->osc.tx.emplace_back(qp->snd_nxt + payload_size, Simulator::Now().GetTimeStep(), wr);
	}else if (m_cc_mode == 14)  // Swift UpdateStateSend: send time per packet
		qp->swf.tx.emplace_back(qp->snd_nxt + payload_size, Simulator::Now().GetTimeStep());
	qp->snd_nxt += payload_size;
	// std::cout << "current snd_nxt is: " << qp->snd_nxt << ", the window is: " << qp->m_win << std::endl;
	qp->m_ipid++;

	// return
	return p;
}

bool RdmaHw::s_tokenBucket = true; // FIX-031
std::map<std::tuple<uint32_t, uint32_t, uint16_t>, uint64_t> RdmaHw::s_pnPrior;
FILE *RdmaHw::s_pnTrace = nullptr;
FILE *RdmaHw::s_pnAcks = nullptr;
uint64_t RdmaHw::s_pnNetRtt = 0;
uint32_t RdmaHw::s_pnColl = 0;
std::map<std::pair<uint32_t, uint32_t>, uint64_t> RdmaHw::s_pnFwdBase;

void RdmaHw::PktSent(Ptr<RdmaQueuePair> qp, Ptr<Packet> pkt, Time interframeGap){
	qp->lastPktSize = pkt->GetSize();
	UpdateNextAvail(qp, interframeGap, pkt->GetSize());
}

void RdmaHw::UpdateNextAvail(Ptr<RdmaQueuePair> qp, Time interframeGap, uint32_t pkt_size){
	// FIX-018: the gap runs from the packet's exact start (set by the device) instead of the whole ns,
	// so a qp paced at the line rate stays in step with the device and the pacing rate is exact
	uint64_t gap;
	if (m_rateBound)
		gap = qp->m_rate.CalculateBytesTxFs(pkt_size);
	else
		gap = qp->m_max_rate.CalculateBytesTxFs(pkt_size);
	int64_t step = interframeGap.GetNanoSeconds() * 1000000 + (int64_t)gap;
	int64_t end;
	if (s_tokenBucket){
		// FIX-031: token bucket holding one packet: a packet that started late (behind other qps' packets, a pause)
		// keeps the qp's schedule, i.e. the next one may start one step after the earliest start this one had; at
		// most one step is made up (the next start is never before this one's actual start)
		int64_t sched = qp->m_nextAvail.GetNanoSeconds() * 1000000 + qp->m_txRemFs;
		end = std::max(sched + step, qp->m_txStartFs);
	}else
		end = qp->m_txStartFs + step;
	qp->m_txRemFs = end % 1000000;
	qp->m_nextAvail = NanoSeconds(end / 1000000);
}

void RdmaHw::ChangeRate(Ptr<RdmaQueuePair> qp, DataRate new_rate){
	#if 1
	// FIX-018: move the end of the last packet's gap by the exact difference (fs), keeping the carry;
	// a time before 0 means the same as 0 (the qp is available now)
	int64_t end = qp->m_nextAvail.GetNanoSeconds() * 1000000 + qp->m_txRemFs
		+ (int64_t)new_rate.CalculateBytesTxFs(qp->lastPktSize) - (int64_t)qp->m_rate.CalculateBytesTxFs(qp->lastPktSize);
	if (end < 0)
		end = 0;
	qp->m_txRemFs = end % 1000000;
	qp->m_nextAvail = NanoSeconds(end / 1000000);
	// update nic's next avail event
	uint32_t nic_idx = GetNicIdxOfQp(qp);
	m_nic[nic_idx].dev->UpdateNextAvail(qp->m_nextAvail);
	#endif

	// change to new rate
	qp->m_rate = new_rate;
}
/**
 * when nic send a packet, update the bytes it has sent
*/
void RdmaHw::UpdateTxBytes(uint32_t port_id, uint64_t bytes){
	tx_bytes[port_id] += bytes;
}
/**
 * output format:
 * time_ns,node,port,bw_gbps
 * no row for a sampling interval in which the port sent nothing
*/
void RdmaHw::PrintHostBW(FILE* bw_output, uint32_t bw_mon_interval){
	for(int i = 0; i < m_nic.size(); ++i){
		if(tx_bytes[i] == last_tx_bytes[i]){
			continue;
		}
		double bw = (tx_bytes[i] - last_tx_bytes[i]) * 8 * 1e6 / (bw_mon_interval); // bit/s
		bw = bw*1.0 / 1e9; // Gbps
		fprintf(bw_output, "%lu,%u,%u,%f\n", Simulator::Now().GetTimeStep(), m_node->GetId(), i, bw);
		last_tx_bytes[i] = tx_bytes[i];
	}
}
void RdmaHw::ResetBwBaseline(){
	last_tx_bytes = tx_bytes;
}
/**
 * output format:
 * time_ns,src,dst,sport,dport,size_bytes,rate_bps
 * one row whenever a qp's rate differs from its last written rate
*/
void RdmaHw::PrintQPRate(FILE* rate_output){
	std::unordered_map<uint64_t, Ptr<RdmaQueuePair>>::iterator it = m_qpMap.begin();
	for(; it != m_qpMap.end(); it++){
		Ptr<RdmaQueuePair> qp = it->second;
		uint64_t key = it->first;
		if(qp->m_rate.GetBitRate() == last_qp_rate[key]){
			continue;
		}
		fprintf(rate_output, "%lu,%u,%u,%u,%u,%lu,%lu\n", Simulator::Now().GetTimeStep(), qp->m_src, qp->m_dest, qp->sport, qp->dport, qp->m_size, qp->m_rate.GetBitRate());
		last_qp_rate[key] = qp->m_rate.GetBitRate();
	}
}
#define PRINT_LOG 0
/******************************
 * Mellanox's version of DCQCN
 *****************************/
void RdmaHw::UpdateAlphaMlx(Ptr<RdmaQueuePair> q){
	#if PRINT_LOG
	//printf("%lu alpha update: %08x %08x %u %u %.6lf->", Simulator::Now().GetTimeStep(), q->sip.Get(), q->dip.Get(), q->sport, q->dport, q->mlx.m_alpha);
	#endif
	if (q->mlx.m_alpha_cnp_arrived){
		q->mlx.m_alpha = (1 - m_g)*q->mlx.m_alpha + m_g; 	//binary feedback
	}else {
		q->mlx.m_alpha = (1 - m_g)*q->mlx.m_alpha; 	//binary feedback
	}
	#if PRINT_LOG
	//printf("%.6lf\n", q->mlx.m_alpha);
	#endif
	q->mlx.m_alpha_cnp_arrived = false; // clear the CNP_arrived bit
	ScheduleUpdateAlphaMlx(q);
}
void RdmaHw::ScheduleUpdateAlphaMlx(Ptr<RdmaQueuePair> q){
	q->mlx.m_eventUpdateAlpha = Simulator::Schedule(MicroSeconds(m_alpha_resume_interval), &RdmaHw::UpdateAlphaMlx, this, q);
}

void RdmaHw::cnp_received_mlx(Ptr<RdmaQueuePair> q){
	q->mlx.m_alpha_cnp_arrived = true; // set CNP_arrived bit for alpha update
	q->mlx.m_decrease_cnp_arrived = true; // set CNP_arrived bit for rate decrease
	if (q->mlx.m_first_cnp){
		// init alpha
		q->mlx.m_alpha = 1;
		q->mlx.m_alpha_cnp_arrived = false;
		// schedule alpha update
		ScheduleUpdateAlphaMlx(q);
		// schedule rate decrease
		ScheduleDecreaseRateMlx(q, 1); // add 1 ns to make sure rate decrease is after alpha update
		// set rate on first CNP
		q->mlx.m_targetRate = q->m_rate = m_rateOnFirstCNP * q->m_rate;
		q->mlx.m_first_cnp = false;
	}
}

void RdmaHw::CheckRateDecreaseMlx(Ptr<RdmaQueuePair> q){
	ScheduleDecreaseRateMlx(q, 0);
	if (q->mlx.m_decrease_cnp_arrived){
		#if PRINT_LOG
		printf("%lu rate dec: %08x %08x %u %u (%0.3lf %.3lf)->", Simulator::Now().GetTimeStep(), q->sip.Get(), q->dip.Get(), q->sport, q->dport, q->mlx.m_targetRate.GetBitRate() * 1e-9, q->m_rate.GetBitRate() * 1e-9);
		#endif
		bool clamp = true;
		if (!m_EcnClampTgtRate){
			if (q->mlx.m_rpTimeStage == 0)
				clamp = false;
		}
		if (clamp)
			q->mlx.m_targetRate = q->m_rate;
		q->m_rate = std::max(m_minRate, q->m_rate * (1 - q->mlx.m_alpha / 2));
		// reset rate increase related things
		q->mlx.m_rpTimeStage = 0;
		q->mlx.m_decrease_cnp_arrived = false;
		Simulator::Cancel(q->mlx.m_rpTimer);
		q->mlx.m_rpTimer = Simulator::Schedule(MicroSeconds(m_rpgTimeReset), &RdmaHw::RateIncEventTimerMlx, this, q);
		#if PRINT_LOG
		printf("(%.3lf %.3lf)\n", q->mlx.m_targetRate.GetBitRate() * 1e-9, q->m_rate.GetBitRate() * 1e-9);
		#endif
	}
}
void RdmaHw::ScheduleDecreaseRateMlx(Ptr<RdmaQueuePair> q, uint32_t delta){
	q->mlx.m_eventDecreaseRate = Simulator::Schedule(MicroSeconds(m_rateDecreaseInterval) + NanoSeconds(delta), &RdmaHw::CheckRateDecreaseMlx, this, q);
}

void RdmaHw::RateIncEventTimerMlx(Ptr<RdmaQueuePair> q){
	q->mlx.m_rpTimer = Simulator::Schedule(MicroSeconds(m_rpgTimeReset), &RdmaHw::RateIncEventTimerMlx, this, q);
	RateIncEventMlx(q);
	q->mlx.m_rpTimeStage++;
}
void RdmaHw::RateIncEventMlx(Ptr<RdmaQueuePair> q){
	// check which increase phase: fast recovery, active increase, hyper increase
	if (q->mlx.m_rpTimeStage < m_rpgThreshold){ // fast recovery
		FastRecoveryMlx(q);
	}else if (q->mlx.m_rpTimeStage == m_rpgThreshold){ // active increase
		ActiveIncreaseMlx(q);
	}else { // hyper increase
		HyperIncreaseMlx(q);
	}
}

void RdmaHw::FastRecoveryMlx(Ptr<RdmaQueuePair> q){
	#if PRINT_LOG
	printf("%lu fast recovery: %08x %08x %u %u (%0.3lf %.3lf)->", Simulator::Now().GetTimeStep(), q->sip.Get(), q->dip.Get(), q->sport, q->dport, q->mlx.m_targetRate.GetBitRate() * 1e-9, q->m_rate.GetBitRate() * 1e-9);
	#endif
	q->m_rate = (q->m_rate / 2) + (q->mlx.m_targetRate / 2);
	#if PRINT_LOG
	printf("(%.3lf %.3lf)\n", q->mlx.m_targetRate.GetBitRate() * 1e-9, q->m_rate.GetBitRate() * 1e-9);
	#endif
}
void RdmaHw::ActiveIncreaseMlx(Ptr<RdmaQueuePair> q){
	#if PRINT_LOG
	printf("%lu active inc: %08x %08x %u %u (%0.3lf %.3lf)->", Simulator::Now().GetTimeStep(), q->sip.Get(), q->dip.Get(), q->sport, q->dport, q->mlx.m_targetRate.GetBitRate() * 1e-9, q->m_rate.GetBitRate() * 1e-9);
	#endif
	// get NIC
	uint32_t nic_idx = GetNicIdxOfQp(q);
	Ptr<QbbNetDevice> dev = m_nic[nic_idx].dev;
	// increate rate
	q->mlx.m_targetRate += m_rai;
	if (q->mlx.m_targetRate > dev->GetDataRate())
		q->mlx.m_targetRate = dev->GetDataRate();
	q->m_rate = (q->m_rate / 2) + (q->mlx.m_targetRate / 2);
	#if PRINT_LOG
	printf("(%.3lf %.3lf)\n", q->mlx.m_targetRate.GetBitRate() * 1e-9, q->m_rate.GetBitRate() * 1e-9);
	#endif
}
void RdmaHw::HyperIncreaseMlx(Ptr<RdmaQueuePair> q){
	#if PRINT_LOG
	printf("%lu hyper inc: %08x %08x %u %u (%0.3lf %.3lf)->", Simulator::Now().GetTimeStep(), q->sip.Get(), q->dip.Get(), q->sport, q->dport, q->mlx.m_targetRate.GetBitRate() * 1e-9, q->m_rate.GetBitRate() * 1e-9);
	#endif
	// get NIC
	uint32_t nic_idx = GetNicIdxOfQp(q);
	Ptr<QbbNetDevice> dev = m_nic[nic_idx].dev;
	// increate rate
	q->mlx.m_targetRate += m_rhai;
	if (q->mlx.m_targetRate > dev->GetDataRate())
		q->mlx.m_targetRate = dev->GetDataRate();
	q->m_rate = (q->m_rate / 2) + (q->mlx.m_targetRate / 2);
	#if PRINT_LOG
	printf("(%.3lf %.3lf)\n", q->mlx.m_targetRate.GetBitRate() * 1e-9, q->m_rate.GetBitRate() * 1e-9);
	#endif
}

/***********************
 * High Precision CC
 ***********************/
void RdmaHw::HandleAckHp(Ptr<RdmaQueuePair> qp, Ptr<Packet> p, CustomHeader &ch){
	uint64_t ack_seq = ch.ack.seq;
	// update rate
	if (ack_seq > qp->hp.m_lastUpdateSeq){ // if full RTT feedback is ready, do full update
		UpdateRateHp(qp, p, ch, false);
	}else{ // do fast react
		FastReactHp(qp, p, ch);
	}
}

void RdmaHw::UpdateRateHp(Ptr<RdmaQueuePair> qp, Ptr<Packet> p, CustomHeader &ch, bool fast_react){
	uint64_t next_seq = qp->snd_nxt;
	bool print = !fast_react || true;
	if (qp->hp.m_lastUpdateSeq == 0){ // first RTT
		qp->hp.m_lastUpdateSeq = next_seq;
		// store INT
		IntHeader &ih = ch.ack.ih;
		NS_ASSERT(ih.nhop <= IntHeader::maxHop);
		for (uint32_t i = 0; i < ih.nhop; i++)
			qp->hp.hop[i] = ih.hop[i];
		#if PRINT_LOG
		if (print){
			printf("%lu %s %08x %08x %u %u [%u,%u,%u]", Simulator::Now().GetTimeStep(), fast_react? "fast" : "update", qp->sip.Get(), qp->dip.Get(), qp->sport, qp->dport, qp->hp.m_lastUpdateSeq, ch.ack.seq, next_seq);
			for (uint32_t i = 0; i < ih.nhop; i++)
				printf(" %u %lu %lu", ih.hop[i].GetQlen(), ih.hop[i].GetBytes(), ih.hop[i].GetTime());
			printf("\n");
		}
		#endif
	}else {
		// check packet INT
		IntHeader &ih = ch.ack.ih;
		if (ih.nhop <= IntHeader::maxHop){
			double max_c = 0;
			bool inStable = false;
			#if PRINT_LOG
			if (print)
				printf("%lu %s %08x %08x %u %u [%u,%u,%u]", Simulator::Now().GetTimeStep(), fast_react? "fast" : "update", qp->sip.Get(), qp->dip.Get(), qp->sport, qp->dport, qp->hp.m_lastUpdateSeq, ch.ack.seq, next_seq);
			#endif
			// check each hop
			double U = 0;
			uint64_t dt = 0;
			bool updated[IntHeader::maxHop] = {false}, updated_any = false;
			NS_ASSERT(ih.nhop <= IntHeader::maxHop);
			for (uint32_t i = 0; i < ih.nhop; i++){
				if (m_sampleFeedback){
					if (ih.hop[i].GetQlen() == 0 && fast_react)
						continue;
				}
				updated[i] = updated_any = true;
				#if PRINT_LOG
				if (print)
					printf(" %u(%u) %lu(%lu) %lu(%lu)", ih.hop[i].GetQlen(), qp->hp.hop[i].GetQlen(), ih.hop[i].GetBytes(), qp->hp.hop[i].GetBytes(), ih.hop[i].GetTime(), qp->hp.hop[i].GetTime());
				#endif
				uint64_t tau = ih.hop[i].GetTimeDelta(qp->hp.hop[i]);;
				double duration = tau * 1e-9;
				double txRate = (ih.hop[i].GetBytesDelta(qp->hp.hop[i])) * 8 / duration;
				double u = txRate / ih.hop[i].GetLineRate() + (double)std::min(ih.hop[i].GetQlen(), qp->hp.hop[i].GetQlen()) * qp->m_max_rate.GetBitRate() / ih.hop[i].GetLineRate() /qp->m_win;
				#if PRINT_LOG
				if (print)
					printf(" %.3lf %.3lf", txRate, u);
				#endif
				if (!m_multipleRate){
					// for aggregate (single R)
					if (u > U){
						U = u;
						dt = tau;
					}
				}else {
					// for per hop (per hop R)
					if (tau > qp->m_baseRtt)
						tau = qp->m_baseRtt;
					qp->hp.hopState[i].u = (qp->hp.hopState[i].u * (qp->m_baseRtt - tau) + u * tau) / double(qp->m_baseRtt);
				}
				qp->hp.hop[i] = ih.hop[i];
			}

			DataRate new_rate;
			int32_t new_incStage;
			DataRate new_rate_per_hop[IntHeader::maxHop];
			int32_t new_incStage_per_hop[IntHeader::maxHop];
			if (!m_multipleRate){
				// for aggregate (single R)
				if (updated_any){
					if (dt > qp->m_baseRtt)
						dt = qp->m_baseRtt;
					qp->hp.u = (qp->hp.u * (qp->m_baseRtt - dt) + U * dt) / double(qp->m_baseRtt);
					max_c = qp->hp.u / m_targetUtil;

					if (max_c >= 1 || qp->hp.m_incStage >= m_miThresh){
						new_rate = qp->hp.m_curRate / max_c + m_rai;
						new_incStage = 0;
					}else{
						new_rate = qp->hp.m_curRate + m_rai;
						new_incStage = qp->hp.m_incStage+1;
					}
					if (new_rate < m_minRate)
						new_rate = m_minRate;
					if (new_rate > qp->m_max_rate)
						new_rate = qp->m_max_rate;
					#if PRINT_LOG
					if (print)
						printf(" u=%.6lf U=%.3lf dt=%u max_c=%.3lf", qp->hp.u, U, dt, max_c);
					#endif
					#if PRINT_LOG
					if (print)
						printf(" rate:%.3lf->%.3lf\n", qp->hp.m_curRate.GetBitRate()*1e-9, new_rate.GetBitRate()*1e-9);
					#endif
				}
			}else{
				// for per hop (per hop R)
				new_rate = qp->m_max_rate;
				for (uint32_t i = 0; i < ih.nhop; i++){
					if (updated[i]){
						double c = qp->hp.hopState[i].u / m_targetUtil;
						if (c >= 1 || qp->hp.hopState[i].incStage >= m_miThresh){
							new_rate_per_hop[i] = qp->hp.hopState[i].Rc / c + m_rai;
							new_incStage_per_hop[i] = 0;
						}else{
							new_rate_per_hop[i] = qp->hp.hopState[i].Rc + m_rai;
							new_incStage_per_hop[i] = qp->hp.hopState[i].incStage+1;
						}
						// bound rate
						if (new_rate_per_hop[i] < m_minRate)
							new_rate_per_hop[i] = m_minRate;
						if (new_rate_per_hop[i] > qp->m_max_rate)
							new_rate_per_hop[i] = qp->m_max_rate;
						// find min new_rate
						if (new_rate_per_hop[i] < new_rate)
							new_rate = new_rate_per_hop[i];
						#if PRINT_LOG
						if (print)
							printf(" [%u]u=%.6lf c=%.3lf", i, qp->hp.hopState[i].u, c);
						#endif
						#if PRINT_LOG
						if (print)
							printf(" %.3lf->%.3lf", qp->hp.hopState[i].Rc.GetBitRate()*1e-9, new_rate.GetBitRate()*1e-9);
						#endif
					}else{
						if (qp->hp.hopState[i].Rc < new_rate)
							new_rate = qp->hp.hopState[i].Rc;
					}
				}
				#if PRINT_LOG
				printf("\n");
				#endif
			}
			if (updated_any)
				ChangeRate(qp, new_rate);
			if (!fast_react){
				if (updated_any){
					qp->hp.m_curRate = new_rate;
					qp->hp.m_incStage = new_incStage;
				}
				if (m_multipleRate){
					// for per hop (per hop R)
					for (uint32_t i = 0; i < ih.nhop; i++){
						if (updated[i]){
							qp->hp.hopState[i].Rc = new_rate_per_hop[i];
							qp->hp.hopState[i].incStage = new_incStage_per_hop[i];
						}
					}
				}
			}
		}
		if (!fast_react){
			if (next_seq > qp->hp.m_lastUpdateSeq)
				qp->hp.m_lastUpdateSeq = next_seq; //+ rand() % 2 * m_mtu;
		}
	}
}

void RdmaHw::FastReactHp(Ptr<RdmaQueuePair> qp, Ptr<Packet> p, CustomHeader &ch){
	if (m_fast_react)
		UpdateRateHp(qp, p, ch, true);
}

/**********************
 * TIMELY
 *********************/
void RdmaHw::HandleAckTimely(Ptr<RdmaQueuePair> qp, Ptr<Packet> p, CustomHeader &ch){
	uint64_t ack_seq = ch.ack.seq;
	// update rate
	if (ack_seq > qp->tmly.m_lastUpdateSeq){ // if full RTT feedback is ready, do full update
		UpdateRateTimely(qp, p, ch, false);
	}else{ // do fast react
		FastReactTimely(qp, p, ch);
	}
}
void RdmaHw::UpdateRateTimely(Ptr<RdmaQueuePair> qp, Ptr<Packet> p, CustomHeader &ch, bool us){
	uint64_t next_seq = qp->snd_nxt;
	uint64_t rtt = Simulator::Now().GetTimeStep() - ch.ack.ih.ts;
	bool print = !us;
	if (qp->tmly.m_lastUpdateSeq != 0){ // not first RTT
		int64_t new_rtt_diff = (int64_t)rtt - (int64_t)qp->tmly.lastRtt;
		double rtt_diff = (1 - m_tmly_alpha) * qp->tmly.rttDiff + m_tmly_alpha * new_rtt_diff;
		double gradient = rtt_diff / m_tmly_minRtt;
		bool inc = false;
		double c = 0;
		#if PRINT_LOG
		if (print)
			printf("%lu node:%u rtt:%lu rttDiff:%.0lf gradient:%.3lf rate:%.3lf", Simulator::Now().GetTimeStep(), m_node->GetId(), rtt, rtt_diff, gradient, qp->tmly.m_curRate.GetBitRate() * 1e-9);
		#endif
		if (rtt < m_tmly_TLow){
			inc = true;
		}else if (rtt > m_tmly_THigh){
			c = 1 - m_tmly_beta * (1 - (double)m_tmly_THigh / rtt);
			inc = false;
		}else if (gradient <= 0){
			inc = true;
		}else{
			c = 1 - m_tmly_beta * gradient;
			if (c < 0)
				c = 0;
			inc = false;
		}
		if (inc){
			if (qp->tmly.m_incStage < 5){
				qp->m_rate = qp->tmly.m_curRate + m_rai;
			}else{
				qp->m_rate = qp->tmly.m_curRate + m_rhai;
			}
			if (qp->m_rate > qp->m_max_rate)
				qp->m_rate = qp->m_max_rate;
			if (!us){
				qp->tmly.m_curRate = qp->m_rate;
				qp->tmly.m_incStage++;
				qp->tmly.rttDiff = rtt_diff;
			}
		}else{
			qp->m_rate = std::max(m_minRate, qp->tmly.m_curRate * c);
			if (!us){
				qp->tmly.m_curRate = qp->m_rate;
				qp->tmly.m_incStage = 0;
				qp->tmly.rttDiff = rtt_diff;
			}
		}
		#if PRINT_LOG
		if (print){
			printf(" %c %.3lf\n", inc? '^':'v', qp->m_rate.GetBitRate() * 1e-9);
		}
		#endif
	}
	if (!us && next_seq > qp->tmly.m_lastUpdateSeq){
		qp->tmly.m_lastUpdateSeq = next_seq;
		// update
		qp->tmly.lastRtt = rtt;
	}
}
void RdmaHw::FastReactTimely(Ptr<RdmaQueuePair> qp, Ptr<Packet> p, CustomHeader &ch){
}

/**********************
 * DCTCP
 *********************/
void RdmaHw::HandleAckDctcp(Ptr<RdmaQueuePair> qp, Ptr<Packet> p, CustomHeader &ch){
	uint64_t ack_seq = ch.ack.seq;
	uint8_t cnp = (ch.ack.flags >> qbbHeader::FLAG_CNP) & 1;
	bool new_batch = false;

	// update alpha
	qp->dctcp.m_ecnCnt += (cnp > 0);
	if (ack_seq > qp->dctcp.m_lastUpdateSeq){ // if full RTT feedback is ready, do alpha update
		#if PRINT_LOG
		printf("%lu %s %08x %08x %u %u [%u,%u,%u] %.3lf->", Simulator::Now().GetTimeStep(), "alpha", qp->sip.Get(), qp->dip.Get(), qp->sport, qp->dport, qp->dctcp.m_lastUpdateSeq, ch.ack.seq, qp->snd_nxt, qp->dctcp.m_alpha);
		#endif
		new_batch = true;
		if (qp->dctcp.m_lastUpdateSeq == 0){ // first RTT
			qp->dctcp.m_lastUpdateSeq = qp->snd_nxt;
			qp->dctcp.m_batchSizeOfAlpha = qp->snd_nxt / m_mtu + 1;
		}else {
			double frac = std::min(1.0, double(qp->dctcp.m_ecnCnt) / qp->dctcp.m_batchSizeOfAlpha);
			qp->dctcp.m_alpha = (1 - m_g) * qp->dctcp.m_alpha + m_g * frac;
			qp->dctcp.m_lastUpdateSeq = qp->snd_nxt;
			qp->dctcp.m_ecnCnt = 0;
			qp->dctcp.m_batchSizeOfAlpha = (qp->snd_nxt - ack_seq) / m_mtu + 1;
			#if PRINT_LOG
			printf("%.3lf F:%.3lf", qp->dctcp.m_alpha, frac);
			#endif
		}
		#if PRINT_LOG
		printf("\n");
		#endif
	}

	// check cwr exit
	if (qp->dctcp.m_caState == 1){
		if (ack_seq > qp->dctcp.m_highSeq)
			qp->dctcp.m_caState = 0;
	}

	// check if need to reduce rate: ECN and not in CWR
	if (cnp && qp->dctcp.m_caState == 0){
		#if PRINT_LOG
		printf("%lu %s %08x %08x %u %u %.3lf->", Simulator::Now().GetTimeStep(), "rate", qp->sip.Get(), qp->dip.Get(), qp->sport, qp->dport, qp->m_rate.GetBitRate()*1e-9);
		#endif
		qp->m_rate = std::max(m_minRate, qp->m_rate * (1 - qp->dctcp.m_alpha / 2));
		#if PRINT_LOG
		printf("%.3lf\n", qp->m_rate.GetBitRate() * 1e-9);
		#endif
		qp->dctcp.m_caState = 1;
		qp->dctcp.m_highSeq = qp->snd_nxt;
	}

	// additive inc
	if (qp->dctcp.m_caState == 0 && new_batch)
		qp->m_rate = std::min(qp->m_max_rate, qp->m_rate + m_dctcp_rai);
}

/*********************
 * HPCC-PINT
 ********************/
void RdmaHw::SetPintSmplThresh(double p){
       pint_smpl_thresh = (uint32_t)(65536 * p);
}
void RdmaHw::SetPintStream(int64_t stream){
       m_pintRng->SetStream(stream);
}
void RdmaHw::HandleAckHpPint(Ptr<RdmaQueuePair> qp, Ptr<Packet> p, CustomHeader &ch){
       uint64_t ack_seq = ch.ack.seq;
       if (m_pintRng->GetInteger(0, 65535) >= pint_smpl_thresh)
               return;
       // update rate
       if (ack_seq > qp->hpccPint.m_lastUpdateSeq){ // if full RTT feedback is ready, do full update
               UpdateRateHpPint(qp, p, ch, false);
       }else{ // do fast react
               UpdateRateHpPint(qp, p, ch, true);
       }
}

void RdmaHw::UpdateRateHpPint(Ptr<RdmaQueuePair> qp, Ptr<Packet> p, CustomHeader &ch, bool fast_react){
       uint64_t next_seq = qp->snd_nxt;
       if (qp->hpccPint.m_lastUpdateSeq == 0){ // first RTT
               qp->hpccPint.m_lastUpdateSeq = next_seq;
       }else {
               // check packet INT
               IntHeader &ih = ch.ack.ih;
               double U = Pint::decode_u(ih.GetPower());

               DataRate new_rate;
               int32_t new_incStage;
               double max_c = U / m_targetUtil;

               if (max_c >= 1 || qp->hpccPint.m_incStage >= m_miThresh){
                       new_rate = qp->hpccPint.m_curRate / max_c + m_rai;
                       new_incStage = 0;
               }else{
                       new_rate = qp->hpccPint.m_curRate + m_rai;
                       new_incStage = qp->hpccPint.m_incStage+1;
               }
               if (new_rate < m_minRate)
                       new_rate = m_minRate;
               if (new_rate > qp->m_max_rate)
                       new_rate = qp->m_max_rate;
               ChangeRate(qp, new_rate);
               if (!fast_react){
                       qp->hpccPint.m_curRate = new_rate;
                       qp->hpccPint.m_incStage = new_incStage;
               }
               if (!fast_react){
                       if (next_seq > qp->hpccPint.m_lastUpdateSeq)
                               qp->hpccPint.m_lastUpdateSeq = next_seq; //+ rand() % 2 * m_mtu;
               }
       }
}

/******************************
 * Pronoia (CC_MODE 12): the closed loop (Pronoia docs/design-overview.md section 5; reference src/reference/pronoia.py).
 * A batch holds the ACKs of packets sent after the last update, >= W and >= 3 of them; from its first and last packet:
 *   d     = forward one-way queueing delay of the last packet: receiver time (in the ACK) - send time - forward base
 *   rho   = max(r / C, 1 + (d - y1) / (x2 - x1)), the arrival rate / C;  rho_m the same from the delay change beyond
 *           one packet (the measurement's resolution)
 *   r     = my send rate,  T = now - b0, the loop
 *   dq    = d + (rho_m - 1)(now - x2), the queue the new rate meets
 *   Dt    = pkt + (D - pkt)(1 - r / (rho C)), the share point, while dq <= D; else D = min(K_min / C, RTT_max / 2)
 *   u     = 1 + (Dt - dq) / (T - d + max(Dt, dq) + now - x2);  an empty queue (d <= pkt): 1 + (D - d) / (T - d + D)
 *   R     = u r / rho, on an increase step (u >= max(1, rho)) not below the current rate; + a C per loop; within
 *           [R_min, C] and no faster than the wave's pace (the prior's M); in flight at most max(R (T0 + D), C T0) + R y_rev
 * Constants: W = RTT0 / 2, 3 ACKs, a = 0.001, D <= RTT_max / 2 (OSCAR NSDI'26)
 *****************************/
static const double PN_W = 0.5, PN_A = 0.001;
static const uint32_t PN_N_MIN = 3;

// D, the target queueing delay (ns): K_min / C, at most half the network's base BDP (OSCAR D_target = 1.5 RTT_base)
double RdmaHw::PronoiaTarget(double C){
	return std::min(m_pn_kmin * 8e9 / C, 0.5 * (double)s_pnNetRtt);
}

// bytes in flight at rate R: OSCAR (NSDI'26) Alg. 2 line 12, w = max(u D_target mu, BDP_base) with u mu = R and
// D_target = T0 + D, plus R y_rev: the window spans a round trip, the law sees only the forward queue, and y_rev is the
// latest ACK's own wait on the way back. Compared with the payload in flight (RdmaQueuePair::IsWinBound)
uint32_t RdmaHw::PronoiaWin(Ptr<RdmaQueuePair> qp, double R){
	double C = qp->m_max_rate.GetBitRate(), T0 = (double)qp->m_baseRtt;
	double w = std::max(R * (T0 + PronoiaTarget(C)), C * T0) + R * qp->pn.y_rev;
	return (uint32_t)std::max((uint64_t)m_mtu, (uint64_t)(w / 8e9));
}

void RdmaHw::HandleAckPronoia(Ptr<RdmaQueuePair> qp, Ptr<Packet> p, CustomHeader &ch){
	auto &s = qp->pn;
	uint64_t now = Simulator::Now().GetTimeStep();
	if (ch.l3Prot == 0xFD)                                       // a NACK (none with BER 0 and one path per QP): RecoverQueue
		return;                                                  // cleared the send record; not a measurement sample
	// send time of the acknowledged packet from the sender's record (TIMELY 3.1, Swift 3.2): one ACK per packet
	// (L2_ACK_INTERVAL 1), its sequence number is the end of the packet it acknowledges
	while (!s.tx.empty() && s.tx.front().first < ch.ack.seq)
		s.tx.pop_front();
	if (s.tx.empty() || s.tx.front().first != ch.ack.seq){
		fprintf(stderr, "Pronoia: ACK %lu of node %u sport %u matches no packet in flight\n", ch.ack.seq, m_node->GetId(), qp->sport);
		abort();
	}
	uint64_t ts = s.tx.front().second;
	s.tx.pop_front();
	int64_t t_rx = (int64_t)ts + (int64_t)(uint32_t)(ch.ackRxTime - (uint32_t)ts);  // receiver time: low 32 bits, unwrapped
	uint64_t fwd = s_pnFwdBase.at(std::make_pair(qp->m_src, qp->m_dest));
	double delay = std::max(0.0, (double)t_rx - (double)ts - (double)fwd);
	s.y_rev = std::max(0.0, (double)now - (double)t_rx - ((double)qp->m_baseRtt - (double)fwd));
	uint64_t acked = qp->snd_una > s.una ? qp->snd_una - s.una : 0;
	s.una = qp->snd_una;
	uint32_t hdr = CustomHeader::GetStaticWholeHeaderSize();     // 52 B per data packet: PPP 14, IPv4 20, UDP 8, SeqTs 10
	if (s_pnAcks){  // PRONOIA_TRACE 2: every ACK as the control law receives it; rev: receiver's ACK -> now
		std::lock_guard<std::mutex> lk(s_pnTraceMutex);
		uint64_t unsent = qp->m_size > qp->snd_nxt ? qp->m_size - qp->snd_nxt : 0;
		fprintf(s_pnAcks, "A %lu %u %u %u %lu %u %lu %ld %lu\n", now, m_node->GetId(), qp->dip.Get(), qp->sport, ts,
			(ch.ack.flags >> qbbHeader::FLAG_CNP) & 1, acked, (int64_t)now - t_rx, unsent + (unsent + m_mtu - 1) / m_mtu * hdr);
	}
	if (s.n == 0 && ts < s.t_upd){                               // sent before the last update: not in this batch
		s.b0 = std::max(s.b0, (int64_t)ts);                      // (one update per loop)
		return;
	}
	if (s.n == 0){
		s.x1 = ts; s.y1 = delay; s.a1 = now;
	}
	s.x2 = ts; s.y2 = delay;
	s.n++;
	s.wire += acked + (acked + m_mtu - 1) / m_mtu * hdr;
	if ((double)(now - s.a1) < PN_W * qp->m_baseRtt || s.n < PN_N_MIN || (int64_t)s.x2 <= s.b0)
		return;

	// a message posted to a QP with nothing left to send (persistent QPs, FIX-025) leaves a send pause before this
	// batch: the reference is then one mean sending interval of the batch before its first packet
	if (s.t_post != 0 && (int64_t)s.t_post > s.b0 && s.x1 >= s.t_post && s.x2 > s.x1)
		s.b0 = (int64_t)(s.x1 - (s.x2 - s.x1) / (s.n - 1));
	double C = qp->m_max_rate.GetBitRate(), D = PronoiaTarget(C), pkt = (m_mtu + hdr) * 8e9 / C, Rmin = m_minRate.GetBitRate();
	double d = s.y2, lag = (double)(now - s.x2), T = (double)((int64_t)now - s.b0), span = (double)(s.x2 - s.x1);
	double r = s.wire * 8e9 / (double)((int64_t)s.x2 - s.b0);
	double dy = d - s.y1;
	double rho = std::max(span > 0 ? 1.0 + dy / span : 1.0, r / C);
	dy = dy > 0 ? std::max(0.0, dy - pkt) : std::min(0.0, dy + pkt);
	double rho_m = std::max(span > 0 ? 1.0 + dy / span : 1.0, r / C);
	double dq = std::max(0.0, d + (rho_m - 1) * lag);
	double Dt = dq <= D ? pkt + (D - pkt) * (1 - r / (rho * C)) : D;
	double u = d <= pkt ? 1.0 + (D - d) / (T - d + D) : 1.0 + (Dt - dq) / (T - d + std::max(Dt, dq) + lag);
	double ai = PN_A * C * std::min((double)(now - s.t_upd), T) / ((1 + PN_W) * qp->m_baseRtt);
	double R = u * r / rho;
	if (u >= std::max(1.0, rho))
		R = std::max((double)qp->m_rate.GetBitRate(), R);
	R = std::min(C, std::max(Rmin, R + ai));
	if (s.t_dl > now){                                           // the prior's pace: end at the wave's ideal end (MADD)
		uint64_t unsent = qp->m_size > qp->snd_nxt ? qp->m_size - qp->snd_nxt : 0;
		R = std::min(R, std::max(Rmin, (double)(unsent + (unsent + m_mtu - 1) / m_mtu * hdr) * 8e9 / (double)(s.t_dl - now)));
	}
	uint32_t win = PronoiaWin(qp, R);
	if (s_pnTrace){  // PRONOIA_TRACE 1: one line per batch (diagnosis only)
		std::lock_guard<std::mutex> lk(s_pnTraceMutex);
		fprintf(s_pnTrace, "%lu %u %u %u %u %lu %.1f %lu %.1f %ld %.1f %.6g %.6f %.6f %d %.6g %.6g %.6g %u\n",
			now, m_node->GetId(), qp->dip.Get(), qp->sport, s.n, s.x1, s.y1, s.x2, s.y2, s.b0, d,
			r, rho, u, u >= std::max(1.0, rho) ? 1 : 0, (double)qp->m_rate.GetBitRate(), R, ai, win);
	}
	ChangeRate(qp, DataRate((uint64_t)R));
	qp->m_win = win;
	s.t_upd = now;
	s.b0 = (int64_t)s.x2;
	s.n = 0;
	s.wire = 0;
}

/*********************
 * OSCAR (CC_MODE 13), Zhang et al., NSDI'26. Ported line by line from the authors' code, github.com/NASA-NJU/OSCAR
 * b26a1b7 (GPL-2.0), src/dcb/model/rocev2-oscar.cc/.h (RoCEv2Oscar, OscarBatchedEstimator). Parameters: the paper's
 * Table 4 and the authors' simulation configs (config/oscar-nsdi26/experiments): signal RTT (SignalType "RTT" in every
 * config), D_target = 1.5 x RTT_base (target queue 0.5 x base BDP; 75KB at their 100 Gb/s, 12 us), estimator period
 * tau = 0.5 x RTT_base, U_AI 0.001 (RateAIRatio), U_HAI 0.01 (RateLinearStart), StartRateRatio 1.0, at least 3 ACKs
 * per window (m_nMinWindowSize); the 1 us and 0.5 us margins and the -0.9 clamp are literals of their code.
 * Differences, none in the control law: the send records stay at the sender, as Swift and Pronoia here (their
 * 2-byte data header and the ACK header of the OWD signal are not on the wire); the estimator uses the NIC's line rate
 * (their code has 100e9 fixed); the experimental three-point variant (ThreePointBls, off by default) is left out.
 ********************/
static const double OSC_HAI = 0.01, OSC_TAU = 0.5, OSC_Q = 0.5;
double RdmaHw::s_oscAi = 0.001;   // U_AI (Table 4); OSCAR_AI sets another value (the Fig. 9 config has 0.0012)
uint64_t RdmaHw::s_oscTau = 0;    // estimator period (ns); 0: tau = 0.5 x RTT_base (Table 4); OSCAR_TAU_NS sets a fixed one
static const uint32_t OSC_N_MIN = 3;

// RoCEv2Oscar::SetRateRatio (init: RoCEv2CongestionOps::SetRateRatio, cwnd = ratio x base BDP, used in SetReady)
void RdmaHw::OscarSetRatio(Ptr<RdmaQueuePair> qp, double r, bool init){
	double C = qp->m_max_rate.GetBitRate(), pkt = m_mtu + CustomHeader::GetStaticWholeHeaderSize();
	r = std::min(1.0, std::max((double)m_minRate.GetBitRate() / C, r));  // RoCEv2SocketState::CheckRateRatio
	qp->osc.ratio = r;
	double bdp = (double)(uint64_t)(C / 8 * (qp->m_baseRtt * 1e-9));  // GetBaseBdp (bytes)
	double cwnd = init ? (double)(uint64_t)(r * bdp) : std::min((double)(uint64_t)(r * (bdp + OSC_Q * bdp)), bdp);
	// the socket sends while in-flight packets < ceil(cwnd / packet size) (RoCEv2Socket::SendPendingPacket)
	qp->m_win = std::max(1.0, std::ceil(cwnd / pkt)) * m_mtu;
	ChangeRate(qp, DataRate((uint64_t)(r * C)));
}

void RdmaHw::HandleAckOscar(Ptr<RdmaQueuePair> qp, Ptr<Packet> p, CustomHeader &ch){
	auto &o = qp->osc;
	if (ch.l3Prot == 0xFD)  // NACK: RecoverQueue cleared the records
		return;
	while (!o.tx.empty() && std::get<0>(o.tx.front()) < ch.ack.seq)
		o.tx.pop_front();
	if (o.tx.empty() || std::get<0>(o.tx.front()) != ch.ack.seq){
		fprintf(stderr, "OSCAR: ACK %lu of node %u sport %u matches no packet in flight\n", ch.ack.seq, m_node->GetId(), qp->sport);
		abort();
	}
	double sendTs = (double)std::get<1>(o.tx.front()), wr = std::get<2>(o.tx.front());
	o.tx.pop_front();
	double now = (double)Simulator::Now().GetTimeStep();
	double delay = now - sendTs;                 // SignalType RTT
	double C = qp->m_max_rate.GetBitRate(), pkt = m_mtu + CustomHeader::GetStaticWholeHeaderSize();
	double base = (double)qp->m_baseRtt, target = (1 + OSC_Q) * base, tau = s_oscTau ? (double)s_oscTau : OSC_TAU * base;

	// OscarBatchedEstimator::Update / Calculate
	bool calc = false;
	o.sumX += sendTs; o.sumY += delay; o.sumXX += sendTs * sendTs; o.sumXY += sendTs * delay; o.sumR += wr; o.n++;
	if (o.tsUpdate == 0){
		o.tsUpdate = sendTs + tau;
		o.wndStart = sendTs;
	}
	if (sendTs > o.tsUpdate && o.n >= OSC_N_MIN){
		o.wndEnd = sendTs;
		double denom = o.n * o.sumXX - o.sumX * o.sumX;
		o.k = denom != 0 ? (o.n * o.sumXY - o.sumX * o.sumY) / denom : 0;
		o.avgDelay = o.sumY / o.n;
		o.avgR = o.sumR / o.n;
		o.oracleR = o.n * pkt * 8 / ((o.wndEnd - o.wndStart) / 1e9) / C;
		if (o.wndEnd - o.wndStart > tau * 3){   // windows much wider than tau (idle gaps): noisy gradients
			o.k = 0;
			o.oracleR = 0;
		}
		calc = true;
		// Reset
		o.sumX = o.sumY = o.sumXX = o.sumXY = o.sumR = 0;
		o.n = 0;
		o.tsUpdate = 0;
	}

	double cur = o.ratio;
	if (calc && o.avgDelay < base + 1000){
		cur += OSC_HAI;
		cur = std::min(1., cur);
	}else if (calc){
		// DoRateUpdate (window and rate coupled, WindowRateDecouple false; RTT signal: no RTT correction)
		double k = std::max(o.k, -0.9);
		double scale = target / o.avgDelay;
		double byGrad = o.oracleR / (1. + k);
		double byDelay = o.avgR * scale;
		if (o.avgDelay < base + 1000){
			byDelay = o.oracleR * scale;
			byGrad = byDelay;
		}
		if (o.oracleR == 0 && k == 0)
			byGrad = byDelay;
		if (o.avgDelay < target - 500)
			cur = std::max(byGrad, byDelay);
		else
			cur = std::min(byGrad, byDelay);
		cur += s_oscAi;
		cur = std::min(1., cur);
		NS_ASSERT_MSG(cur > 0, "OSCAR: rate ratio <= 0");
	}
	if (cur != o.ratio)
		OscarSetRatio(qp, cur, false);
}

/*********************
 * Swift (CC_MODE 14), Kumar et al., SIGCOMM'20. Google has published no code; ported line by line from the
 * implementation that the OSCAR authors evaluate (github.com/NASA-NJU/OSCAR b26a1b7, GPL-2.0, rocev2-swift.cc/.h,
 * RoCEv2Swift with IsLimiting). Parameters: the OSCAR authors' Swift configs (config/oscar-nsdi26/experiments/
 * fig10a, fig10b, fig10c swift-25.json): RateAIRatio 0.001 (ai, of the base BDP), Beta 0.8, MaxMdf 0.5, BaseTarget 25 us; the code's
 * defaults for the rest: TargetScaling on, fs_range 4.0 (Swift Fig. 5), ScalingMin 0.1 (used as a ratio of the base
 * BDP, as in their code), MinRateRatio 0.001 (MIN_RATE in the config), cwnd floor 1e-4 x base BDP (their literal).
 * The send times stay at the sender (Swift 3.2); the RTT is the whole round trip (their code: no NIC/fabric split).
 ********************/
static const double SWF_AI = 0.001, SWF_BETA = 0.8, SWF_MAX_MDF = 0.5, SWF_RANGE = 4.0, SWF_FS_MIN = 0.1;
// base target delay (ns): 25 us in the OSCAR authors' Swift config (100 Gb/s); SWIFT_BASE_TARGET_NS sets another one,
// e.g. 6250 = the same bytes of queue at 400 Gb/s (independent review 2026-12-21: run both)
double RdmaHw::s_swfBaseTarget = 25000;

// RoCEv2CongestionOps::SetCwnd (no pacing; below one packet the rate is cwnd / base BDP of the line rate)
void RdmaHw::SwiftSetCwnd(Ptr<RdmaQueuePair> qp, uint64_t cwnd){
	double C = qp->m_max_rate.GetBitRate(), minR = (double)m_minRate.GetBitRate() / C;
	uint64_t pkt = m_mtu + CustomHeader::GetStaticWholeHeaderSize();
	uint64_t bdp = (uint64_t)(C / 8 * (qp->m_baseRtt * 1e-9));
	cwnd = std::max(cwnd, (uint64_t)(minR * bdp));
	double r = cwnd / pkt < 1 ? (double)cwnd / bdp : 1.0;
	r = std::min(1.0, std::max(minR, r));
	qp->swf.cwnd = cwnd;
	qp->m_win = (uint64_t)std::max<uint64_t>(1, (cwnd + pkt - 1) / pkt) * m_mtu;  // ceil(cwnd / packet size) packets
	if (r * C != (double)qp->m_rate.GetBitRate())
		ChangeRate(qp, DataRate((uint64_t)(r * C)));
}

void RdmaHw::HandleAckSwift(Ptr<RdmaQueuePair> qp, Ptr<Packet> p, CustomHeader &ch){
	auto &w = qp->swf;
	if (ch.l3Prot == 0xFD)
		return;
	while (!w.tx.empty() && w.tx.front().first < ch.ack.seq)
		w.tx.pop_front();
	if (w.tx.empty() || w.tx.front().first != ch.ack.seq){
		fprintf(stderr, "Swift: ACK %lu of node %u sport %u matches no packet in flight\n", ch.ack.seq, m_node->GetId(), qp->sport);
		abort();
	}
	uint64_t now = Simulator::Now().GetTimeStep();
	double delay = (double)(now - w.tx.front().second);
	w.tx.pop_front();
	double C = qp->m_max_rate.GetBitRate(), pkt = m_mtu + CustomHeader::GetStaticWholeHeaderSize();
	double bdp = (double)(uint64_t)(C / 8 * (qp->m_baseRtt * 1e-9));
	// GetTargetDelay: base_target + base RTT + range x base_target, range = max(0, min(fs_range, fs_range g (1/sqrt(c) - 1)))
	double gamma = 1. / (1. / std::sqrt(SWF_FS_MIN) - 1.);
	double c = std::min(1.0, (double)w.cwnd / bdp);
	double range = std::max(0.0, std::min(SWF_RANGE, SWF_RANGE * gamma * (1.0 / std::sqrt(c) - 1.0)));
	double target = s_swfBaseTarget + (double)qp->m_baseRtt + range * s_swfBaseTarget;
	if (delay < target){
		double cwndPkts = ((double)w.cwnd + pkt - 1.0) / pkt;
		if (cwndPkts < 1)
			cwndPkts = 1.0;
		SwiftSetCwnd(qp, (uint64_t)(w.cwnd + SWF_AI * bdp / cwndPkts));
	}else if (now >= w.canDecAt){
		double factor = std::min(SWF_BETA * (delay - target) / delay, SWF_MAX_MDF);
		uint64_t cwnd = (uint64_t)(w.cwnd * (1.0 - factor));
		cwnd = std::max(cwnd, (uint64_t)(1e-4 * bdp));
		SwiftSetCwnd(qp, cwnd);
		w.canDecAt = now + (uint64_t)delay;  // m_canDecreaseTimer: one decrease per RTT
	}
}

}
