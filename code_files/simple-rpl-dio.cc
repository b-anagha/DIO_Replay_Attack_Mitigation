// simple-rpl-dio.cc
#include "simple-rpl-dio.h"
#include "ns3/log.h"
#include "ns3/simulator.h"
#include "ns3/udp-socket-factory.h"
#include "ns3/inet6-socket-address.h"
#include "ns3/ipv6.h"
#include "ns3/uinteger.h"
#include "ns3/double.h"
#include "ns3/string.h"

namespace ns3 {

NS_LOG_COMPONENT_DEFINE("SimpleRplDio");

// ============================================================================
// SimpleDioHeader Implementation
// ============================================================================

SimpleDioHeader::SimpleDioHeader()
    : m_rank(0xFFFF),
      m_dodagId(Ipv6Address::GetZero()),
      m_version(0),
      m_sequenceNumber(0)
{
}

SimpleDioHeader::~SimpleDioHeader()
{
}

TypeId 
SimpleDioHeader::GetTypeId()
{
    static TypeId tid = TypeId("ns3::SimpleDioHeader")
        .SetParent<Header>()
        .AddConstructor<SimpleDioHeader>();
    return tid;
}

TypeId 
SimpleDioHeader::GetInstanceTypeId() const
{
    return GetTypeId();
}

void 
SimpleDioHeader::SetRank(uint16_t rank)
{
    m_rank = rank;
}

uint16_t 
SimpleDioHeader::GetRank() const
{
    return m_rank;
}

void 
SimpleDioHeader::SetDodagId(Ipv6Address id)
{
    m_dodagId = id;
}

Ipv6Address 
SimpleDioHeader::GetDodagId() const
{
    return m_dodagId;
}

void 
SimpleDioHeader::SetVersion(uint8_t version)
{
    m_version = version;
}

uint8_t 
SimpleDioHeader::GetVersion() const
{
    return m_version;
}

void 
SimpleDioHeader::SetSequenceNumber(uint16_t seq)
{
    m_sequenceNumber = seq;
}

uint16_t 
SimpleDioHeader::GetSequenceNumber() const
{
    return m_sequenceNumber;
}

uint32_t 
SimpleDioHeader::GetSerializedSize() const
{
    return 2 + 16 + 1 + 2;  // rank(2) + dodagId(16) + version(1) + sequence(2)
}

void 
SimpleDioHeader::Serialize(Buffer::Iterator start) const
{
    start.WriteHtonU16(m_rank);
    
    uint8_t buf[16];
    m_dodagId.Serialize(buf);
    start.Write(buf, 16);
    
    start.WriteU8(m_version);
    start.WriteHtonU16(m_sequenceNumber);
}

uint32_t 
SimpleDioHeader::Deserialize(Buffer::Iterator start)
{
    m_rank = start.ReadNtohU16();
    
    uint8_t buf[16];
    start.Read(buf, 16);
    m_dodagId = Ipv6Address::Deserialize(buf);
    
    m_version = start.ReadU8();
    m_sequenceNumber = start.ReadNtohU16();
    
    return GetSerializedSize();
}

void 
SimpleDioHeader::Print(std::ostream &os) const
{
    os << "DIO: rank=" << m_rank 
       << " dodag=" << m_dodagId 
       << " ver=" << (uint32_t)m_version
       << " seq=" << m_sequenceNumber;
}

// ============================================================================
// SimpleRplNode Implementation
// ============================================================================

NS_OBJECT_ENSURE_REGISTERED(SimpleRplNode);

TypeId 
SimpleRplNode::GetTypeId()
{
    static TypeId tid = TypeId("ns3::SimpleRplNode")
        .SetParent<Application>()
        .AddConstructor<SimpleRplNode>()
        .AddAttribute("DioInterval",
                      "Time between DIO transmissions",
                      TimeValue(Seconds(10.0)),
                      MakeTimeAccessor(&SimpleRplNode::m_dioInterval),
                      MakeTimeChecker())
        .AddAttribute("Port",
                      "Port number for RPL communication",
                      UintegerValue(5683),
                      MakeUintegerAccessor(&SimpleRplNode::m_port),
                      MakeUintegerChecker<uint16_t>());
    return tid;
}

SimpleRplNode::SimpleRplNode()
    : m_isRoot(false),
      m_rank(0xFFFF),
      m_version(1),
      m_dioInterval(Seconds(10.0)),
      m_mySequenceNumber(0),
      m_port(5683),
      m_diosSent(0),
      m_diosReceived(0),
      m_replaysDetected(0)
{
}

SimpleRplNode::~SimpleRplNode()
{
}

void 
SimpleRplNode::SetIsRoot(bool isRoot)
{
    m_isRoot = isRoot;
    if (m_isRoot) {
        m_rank = 256;  // Root has low rank
    }
}

void 
SimpleRplNode::SetRank(uint16_t rank)
{
    m_rank = rank;
}

void 
SimpleRplNode::StartApplication()
{
    NS_LOG_FUNCTION(this);
    
    // Create UDP socket for sending/receiving DIOs
    if (!m_socket) {
        TypeId tid = TypeId::LookupByName("ns3::UdpSocketFactory");
        m_socket = Socket::CreateSocket(GetNode(), tid);
        
        // CRITICAL FIX: Check if socket was created successfully
        if (!m_socket) {
            NS_LOG_ERROR("Failed to create socket");
            return;
        }
        
        Inet6SocketAddress local = Inet6SocketAddress(Ipv6Address::GetAny(), m_port);
        if (m_socket->Bind(local) == -1) {
            NS_LOG_ERROR("Failed to bind socket");
            return;
        }
        
        /// CRITICAL FIX: Bind socket to specific interface for multicast
Ptr<Ipv6> ipv6 = GetNode()->GetObject<Ipv6>();
if (ipv6 && ipv6->GetNInterfaces() > 1) {
    // Use the first non-loopback interface (usually interface 1)
    Ptr<NetDevice> dev = GetNode()->GetDevice(0);
    m_socket->BindToNetDevice(dev);

    // Enable reception of IPv6 multicast packets
    m_socket->SetIpv6RecvHopLimit(true);
    m_socket->SetIpv6RecvTclass(true);

    // Join IPv6 multicast group ff02::1a (RPL)
    Ipv6Address rplMulticast = Ipv6Address("ff02::1a");
    m_socket->Ipv6JoinGroup(rplMulticast);   // <<-- use this API
    NS_LOG_INFO("Node " << GetNode()->GetId()
                << " bound to device 0 and joined multicast group "
                << rplMulticast);
}


        // Join the RPL multicast group so this node receives DIOs


        
        m_socket->SetRecvCallback(MakeCallback(&SimpleRplNode::ReceiveDio, this));
        m_socket->SetAllowBroadcast(true);
    }
    
    // CRITICAL FIX: Get DODAG ID safely for root nodes
    if (m_isRoot) {
        Ptr<Ipv6> ipv6 = GetNode()->GetObject<Ipv6>();
        if (ipv6) {
            // Find a valid global IPv6 address
            bool foundAddress = false;
            for (uint32_t i = 0; i < ipv6->GetNInterfaces(); i++) {
                for (uint32_t j = 0; j < ipv6->GetNAddresses(i); j++) {
                    Ipv6InterfaceAddress addr = ipv6->GetAddress(i, j);
                    if (addr.GetScope() == Ipv6InterfaceAddress::GLOBAL) {
                        m_dodagId = addr.GetAddress();
                        foundAddress = true;
                        NS_LOG_INFO("Root node using DODAG ID: " << m_dodagId);
                        break;
                    }
                }
                if (foundAddress) break;
            }
            
            // Fallback: use any non-loopback address
            if (!foundAddress) {
                for (uint32_t i = 1; i < ipv6->GetNInterfaces(); i++) {
                    if (ipv6->GetNAddresses(i) > 0) {
                        m_dodagId = ipv6->GetAddress(i, 0).GetAddress();
                        NS_LOG_INFO("Root node using fallback DODAG ID: " << m_dodagId);
                        foundAddress = true;
                        break;
                    }
                }
            }
            
            // Last resort: use a fixed address
            if (!foundAddress) {
                m_dodagId = Ipv6Address("2001:db8::1");
                NS_LOG_WARN("Root node using hardcoded DODAG ID: " << m_dodagId);
            }
        } else {
            NS_LOG_ERROR("No IPv6 object found on root node");
            m_dodagId = Ipv6Address("2001:db8::1");
        }
    }
    
    // Schedule first DIO
    ScheduleNextDio();
}

void 
SimpleRplNode::StopApplication()
{
    NS_LOG_FUNCTION(this);
    
    if (m_socket) {
        m_socket->Close();
    }
    Simulator::Cancel(m_sendEvent);
}

void 
SimpleRplNode::ScheduleNextDio()
{
    Time next = m_dioInterval;
    m_sendEvent = Simulator::Schedule(next, &SimpleRplNode::SendDio, this);
}

void 
SimpleRplNode::SendDio()
{
    NS_LOG_FUNCTION(this);
    
    // CRITICAL FIX: Check socket before sending
    if (!m_socket) {
        NS_LOG_ERROR("Socket not initialized, cannot send DIO");
        return;
    }
    
    // Create DIO header
    SimpleDioHeader dioHeader;
    dioHeader.SetRank(m_rank);
    dioHeader.SetDodagId(m_dodagId);
    dioHeader.SetVersion(m_version);
    dioHeader.SetSequenceNumber(m_mySequenceNumber++);  // Increment sequence
    
    // Create packet
    Ptr<Packet> packet = Create<Packet>();
    packet->AddHeader(dioHeader);
    
    // Send to multicast (all nodes)
    Inet6SocketAddress remote = Inet6SocketAddress(
        Ipv6Address("ff02::1a"),  // RPL multicast address
        m_port
    );
    
    int result = m_socket->SendTo(packet, 0, remote);
    if (result >= 0) {
        m_diosSent++;
        NS_LOG_INFO("Node " << GetNode()->GetId() 
                    << " sent DIO seq=" << (m_mySequenceNumber - 1)
                    << " rank=" << m_rank);
    } else {
        NS_LOG_WARN("Failed to send DIO from node " << GetNode()->GetId());
    }
    
    // Schedule next DIO
    ScheduleNextDio();
}

void
SimpleRplNode::ReceiveDio(Ptr<Socket> socket)
{
    Ptr<Packet> packet;
    Address from;
    while ((packet = socket->RecvFrom(from)))
    {
        Ipv6Address sender = Inet6SocketAddress::ConvertFrom(from).GetIpv6();
        SimpleDioHeader header;
        packet->PeekHeader(header);

        uint16_t seq = header.GetSequenceNumber();
        uint16_t rank = header.GetRank();

        m_diosReceived++;

        // Replay detection with node binding (per-sender sequence tracking)
        bool isReplay = CheckReplay(sender, seq);
        if (isReplay)
        {
            NS_LOG_WARN("Node " << GetNode()->GetId()
                         << " detected replay from " << sender
                         << " (seq=" << seq << ")");
            continue; // ignore replayed DIO
        }

        // If valid, process the DIO normally
        ProcessValidDio(header, sender);
    }
}

bool
SimpleRplNode::CheckReplay(Ipv6Address sender, uint16_t sequence)
{
    auto it = m_neighbors.find(sender);
    if (it == m_neighbors.end())
    {
        // First DIO seen from this node — create entry
        NeighborInfo info;
        info.lastSeenSequence = sequence;
        info.lastUpdate = Simulator::Now();
        info.rank = 0;
        m_neighbors[sender] = info;
        return false; // Not a replay
    }

    // Compare with previously seen sequence number
    if (sequence <= it->second.lastSeenSequence)
    {
        NS_LOG_WARN("Node " << GetNode()->GetId()
                     << " DETECTED REPLAY from " << sender
                     << " seq=" << sequence
                     << " (last=" << it->second.lastSeenSequence << ")");
        m_replaysDetected++;
        return true; // Replay detected
    }

    // Update neighbor record with latest sequence number
    it->second.lastSeenSequence = sequence;
    it->second.lastUpdate = Simulator::Now();
    return false;
}

void
SimpleRplNode::ProcessValidDio(const SimpleDioHeader &header, Ipv6Address sender)
{
    NS_LOG_INFO("Node " << GetNode()->GetId()
                << " received valid DIO from " << sender
                << " seq=" << header.GetSequenceNumber()
                << " rank=" << header.GetRank());

    // Update neighbor info
    auto it = m_neighbors.find(sender);
    if (it != m_neighbors.end())
    {
        it->second.rank = header.GetRank();
        it->second.lastUpdate = Simulator::Now();
    }

    // Optionally trigger DODAG join logic or re-broadcast DIOs if needed
    // Example: respond only if this node is not the root
    if (!m_isRoot && m_dioRebroadcasts < MAX_REBROADCASTS)
{
    m_dioRebroadcasts++;
    Simulator::Schedule(Seconds(2.0), &SimpleRplNode::SendDio, this);
}

}




void 
SimpleRplNode::UpdateNeighborSequence(Ipv6Address sender, uint16_t sequence)
{
    NeighborInfo info;
    info.lastSeenSequence = sequence;
    info.lastUpdate = Simulator::Now();
    info.rank = 0;  // Will be updated in ProcessValidDio
    
    m_neighbors[sender] = info;
}



// ============================================================================
// SimpleRplAttacker Implementation
// ============================================================================

NS_OBJECT_ENSURE_REGISTERED(SimpleRplAttacker);

TypeId 
SimpleRplAttacker::GetTypeId()
{
    static TypeId tid = TypeId("ns3::SimpleRplAttacker")
        .SetParent<Application>()
        .AddConstructor<SimpleRplAttacker>()
        .AddAttribute("Port",
                      "Port number for RPL communication",
                      UintegerValue(5683),
                      MakeUintegerAccessor(&SimpleRplAttacker::m_port),
                      MakeUintegerChecker<uint16_t>());
    return tid;
}

SimpleRplAttacker::SimpleRplAttacker()
    : m_port(5683),
      m_replayDelay(Seconds(5.0)),
      m_replaysPerformed(0)
{
}

SimpleRplAttacker::~SimpleRplAttacker()
{
}

void 
SimpleRplAttacker::SetTargetNode(Ipv6Address target)
{
    m_targetNode = target;
}

void 
SimpleRplAttacker::SetReplayDelay(Time delay)
{
    m_replayDelay = delay;
}

void 
SimpleRplAttacker::StartApplication()
{
    NS_LOG_FUNCTION(this);
    
    // Socket for capturing DIOs
    TypeId tid = TypeId::LookupByName("ns3::UdpSocketFactory");
    m_captureSocket = Socket::CreateSocket(GetNode(), tid);
    
    if (!m_captureSocket) {
        NS_LOG_ERROR("Attacker failed to create capture socket");
        return;
    }
    
    Inet6SocketAddress local = Inet6SocketAddress(Ipv6Address::GetAny(), m_port);
    if (m_captureSocket->Bind(local) == -1) {
        NS_LOG_ERROR("Attacker failed to bind capture socket");
        return;
    }
    
    // CRITICAL FIX: Bind to network device for multicast
    if (GetNode()->GetNDevices() > 0) {
        m_captureSocket->BindToNetDevice(GetNode()->GetDevice(0));
    }
    
    m_captureSocket->SetRecvCallback(MakeCallback(&SimpleRplAttacker::CaptureDio, this));
    
    // Socket for replaying
    m_replaySocket = Socket::CreateSocket(GetNode(), tid);
    if (!m_replaySocket) {
        NS_LOG_ERROR("Attacker failed to create replay socket");
        return;
    }
    
    // CRITICAL FIX: Bind replay socket to network device too
    if (GetNode()->GetNDevices() > 0) {
        m_replaySocket->BindToNetDevice(GetNode()->GetDevice(0));
    }
    
    Ipv6Address rplMulticast = Ipv6Address("ff02::1a");
    m_captureSocket->Ipv6JoinGroup(rplMulticast);
    NS_LOG_INFO("Attacker node " << GetNode()->GetId() 
                << " joined multicast group " << rplMulticast);}

void 
SimpleRplAttacker::StopApplication()
{
    NS_LOG_FUNCTION(this);
    
    if (m_captureSocket) {
        m_captureSocket->Close();
    }
    if (m_replaySocket) {
        m_replaySocket->Close();
    }
    Simulator::Cancel(m_replayEvent);
}

void 
SimpleRplAttacker::CaptureDio(Ptr<Socket> socket)
{
    Ptr<Packet> packet;
    Address from;
    
    while ((packet = socket->RecvFrom(from))) {
        // Make a copy for later replay
        Ptr<Packet> copy = packet->Copy();
        m_capturedDios.push_back(copy);
        
        NS_LOG_WARN("Attacker captured DIO, total: " << m_capturedDios.size());
        
        // Schedule first replay attack if not already scheduled
        if (m_capturedDios.size() == 1) {
            m_replayEvent = Simulator::Schedule(m_replayDelay, 
                                                &SimpleRplAttacker::ReplayAttack, 
                                                this);
        }
    }
}

void 
SimpleRplAttacker::ReplayAttack()
{
    if (m_capturedDios.empty() || !m_replaySocket) {
        return;
    }
    
    // Replay the first captured DIO
    Ptr<Packet> replayPacket = m_capturedDios[0]->Copy();
    
    Inet6SocketAddress remote = Inet6SocketAddress(
        Ipv6Address("ff02::1a"),
        m_port
    );
    
    int result = m_replaySocket->SendTo(replayPacket, 0, remote);
    if (result >= 0) {
        m_replaysPerformed++;
        NS_LOG_WARN("Attacker REPLAYED DIO (attack #" << m_replaysPerformed << ")");
    }
    
    // Schedule next replay
    m_replayEvent = Simulator::Schedule(m_replayDelay, 
                                        &SimpleRplAttacker::ReplayAttack, 
                                        this);
}

} // namespace ns3