// simple-rpl-dio.h
// Simplified RPL DIO implementation for NS-3 with sequence number replay protection

#ifndef SIMPLE_RPL_DIO_H
#define SIMPLE_RPL_DIO_H

#include "ns3/application.h"
#include "ns3/ipv6-address.h"
#include "ns3/socket.h"
#include "ns3/packet.h"
#include "ns3/header.h"
#include <map>

namespace ns3 {

/**
 * DIO Header with Sequence Number
 */
class SimpleDioHeader : public Header
{
public:
    SimpleDioHeader();
    virtual ~SimpleDioHeader();
    
    // Standard RPL fields
    void SetRank(uint16_t rank);
    uint16_t GetRank() const;
    void SetDodagId(Ipv6Address id);
    Ipv6Address GetDodagId() const;
    void SetVersion(uint8_t version);
    uint8_t GetVersion() const;
    
    // NEW: Sequence number field
    void SetSequenceNumber(uint16_t seq);
    uint16_t GetSequenceNumber() const;
    
    // Header serialization
    static TypeId GetTypeId();
    virtual TypeId GetInstanceTypeId() const;
    virtual uint32_t GetSerializedSize() const;
    virtual void Serialize(Buffer::Iterator start) const;
    virtual uint32_t Deserialize(Buffer::Iterator start);
    virtual void Print(std::ostream &os) const;
    
private:
    uint16_t m_rank;
    Ipv6Address m_dodagId;
    uint8_t m_version;
    uint16_t m_sequenceNumber;  // Per-node DIO counter

};

/**
 * RPL Node Application with Replay Detection
 */
class SimpleRplNode : public Application
{
public:
    static TypeId GetTypeId();
    
    SimpleRplNode();
    virtual ~SimpleRplNode();
    
    void SetIsRoot(bool isRoot);
    void SetRank(uint16_t rank);
    
    // Statistics
    uint32_t GetDiosSent() const { return m_diosSent; }
    uint32_t GetDiosReceived() const { return m_diosReceived; }
    uint32_t GetReplaysDetected() const { return m_replaysDetected; }
    uint32_t m_dioRebroadcasts;  // track number of DIOs re-sent
static const uint32_t MAX_REBROADCASTS = 3; // or 5

    
protected:
    virtual void StartApplication();
    virtual void StopApplication();
    
private:
    void SendDio();
    void ReceiveDio(Ptr<Socket> socket);
    bool CheckReplay(Ipv6Address sender, uint16_t sequence);
    void UpdateNeighborSequence(Ipv6Address sender, uint16_t sequence);
    void ProcessValidDio(const SimpleDioHeader &header, Ipv6Address sender);
    void ScheduleNextDio();
    
    // Configuration
    bool m_isRoot;
    uint16_t m_rank;
    Ipv6Address m_dodagId;
    uint8_t m_version;
    Time m_dioInterval;
    
    // Sequence tracking
    uint16_t m_mySequenceNumber;
    
    struct NeighborInfo {
        uint16_t lastSeenSequence;
        Time lastUpdate;
        uint16_t rank;
    };
    std::map<Ipv6Address, NeighborInfo> m_neighbors;
    
    // Network
    Ptr<Socket> m_socket;
    uint16_t m_port;
    
    // Statistics
    uint32_t m_diosSent;
    uint32_t m_diosReceived;
    uint32_t m_replaysDetected;
    
    EventId m_sendEvent;
};

/**
 * RPL Attacker Application
 */
class SimpleRplAttacker : public Application
{
public:
    static TypeId GetTypeId();
    
    SimpleRplAttacker();
    virtual ~SimpleRplAttacker();
    
    void SetTargetNode(Ipv6Address target);
    void SetReplayDelay(Time delay);
    // Add to simple-rpl-dio.h:
    uint32_t GetReplaysPerformed() const { return m_replaysPerformed; } 
    
protected:
    virtual void StartApplication();
    virtual void StopApplication();
    
private:
    void CaptureDio(Ptr<Socket> socket);
    void ReplayAttack();
    
    Ptr<Socket> m_captureSocket;
    Ptr<Socket> m_replaySocket;
    uint16_t m_port;
    
    std::vector<Ptr<Packet>> m_capturedDios;
    Ipv6Address m_targetNode;
    Time m_replayDelay;
    
    EventId m_replayEvent;
    uint32_t m_replaysPerformed;
};

} // namespace ns3

#endif // SIMPLE_RPL_DIO_H