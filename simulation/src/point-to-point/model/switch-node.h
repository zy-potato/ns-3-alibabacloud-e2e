#ifndef SWITCH_NODE_H
#define SWITCH_NODE_H

#include <unordered_map>
#include <ns3/node.h>
#include "qbb-net-device.h"
#include "switch-mmu.h"
#include "pint.h"

namespace ns3 {

class Packet;

class SwitchNode : public Node{
	static const uint32_t pCnt = 1025;	// Number of ports used
	static const uint32_t qCnt = 8;	// Number of queues/priorities used
	uint32_t m_ecmpSeed;
	Ptr<UniformRandomVariable> m_pintRng; // FIX-010: per-switch RNG for PINT sampling
	std::unordered_map<uint32_t, std::vector<int> > m_rtTable; // map from ip address (u32) to possible ECMP port (index of dev)
	std::set<uint32_t> active_ports;	// record active ports in switch

	// monitor of PFC
	uint64_t m_txBytes[pCnt]; // counter of tx bytes

	uint32_t m_lastPktSize[pCnt];
	uint64_t m_lastPktTs[pCnt]; // ns
	double m_u[pCnt];

protected:
	bool m_ecnEnabled;
	uint32_t m_ccMode;
	uint64_t m_maxRtt;

	uint32_t m_ackHighPrio; // set high priority for ACK/NACK

private:
	int GetOutDev(Ptr<const Packet>, CustomHeader &ch);
	void SendToDev(Ptr<Packet>p, CustomHeader &ch);
	static uint32_t EcmpHash(const uint8_t* key, size_t len, uint32_t seed);
	void CheckAndSendPfc(uint32_t inDev, uint32_t qIndex);
	void CheckAndSendResume(uint32_t inDev, uint32_t qIndex);
public:
	Ptr<SwitchMmu> m_mmu;

	static TypeId GetTypeId (void);
	SwitchNode();
	void SetEcmpSeed(uint32_t seed);
	// FIX-028: the egress device a data packet (sip, dip, sport, dport) takes here, as GetOutDev; -1 when no route
	int EcmpEgress(uint32_t sip, uint32_t dip, uint16_t sport, uint16_t dport);
	void SetPintStream(int64_t stream);
	void AddTableEntry(Ipv4Address &dstAddr, uint32_t intf_idx);
	void ClearTable();
	bool SwitchReceiveFromDevice(Ptr<NetDevice> device, Ptr<Packet> packet, CustomHeader &ch);
	void SwitchNotifyDequeue(uint32_t ifIndex, uint32_t qIndex, Ptr<Packet> p);

	// for approximate calc in PINT
	int logres_shift(int b, int l);
	int log2apprx(int x, int b, int m, int l); // given x of at most b bits, use most significant m bits of x, calc the result in l bits
	
	// for monitor
	uint64_t last_txBytes[pCnt]; // last sampling of the counter of tx bytes
	uint64_t last_qlen[pCnt][qCnt]; // last written length of each queue
	
	/**
	 * output format:
	 * time_ns,node,port,queue,qlen_bytes,port_bytes
	 * one row whenever a queue differs from its last written length
	 */
	void PrintSwitchQlen(FILE* qlen_output);
	/**
	 * output format:
	 * time_ns,node,port,bw_gbps
	 * no row for a sampling interval in which the port sent nothing
	 */
	void PrintSwitchBw(FILE* bw_output, uint32_t bw_mon_interval);
	void ResetBwBaseline(); // bytes sent before this call are not reported
};

} /* namespace ns3 */

#endif /* SWITCH_NODE_H */
