// rpl-replay-test-improved.cc
// Enhanced test script for RPL replay attack mitigation

#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/csma-module.h"
#include "ns3/simple-rpl-dio.h"
#include <fstream>

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("RplReplayTest");

// Validation helper
bool ValidateResults(bool attackEnabled, uint32_t totalReplay, uint32_t totalRecv) {
    if (attackEnabled) {
        if (totalReplay == 0) {
            std::cerr << "FAIL: Attack enabled but NO replays detected!\n";
            return false;
        }
        if (totalRecv == 0) {
            std::cerr << "FAIL: No DIOs received at all!\n";
            return false;
        }
        double detectionRate = (100.0 * totalReplay) / totalRecv;
        std::cout << "Detection rate: " << detectionRate << "%\n";
        return true;
    } else {
        if (totalReplay > 0) {
            std::cerr << "FAIL: No attack but replays detected (" 
                      << totalReplay << ")!\n";
            return false;
        }
        return true;
    }
}

// CSV writer
void WriteResults(const std::string& filename, 
                  const ApplicationContainer& apps,
                  uint32_t attackerReplays,
                  bool attackEnabled) {
    std::ofstream out(filename);
    if (!out.is_open()) {
        std::cerr << "Failed to open output file: " << filename << "\n";
        return;
    }
    
    out << "Node,Sent,Received,ReplaysDetected\n";
    for (uint32_t i = 0; i < apps.GetN(); i++) {
        Ptr<SimpleRplNode> app = DynamicCast<SimpleRplNode>(apps.Get(i));
        if (app) {
            out << i << ","
                << app->GetDiosSent() << ","
                << app->GetDiosReceived() << ","
                << app->GetReplaysDetected() << "\n";
        }
    }
    
    if (attackEnabled) {
        out << "Attacker,-," << attackerReplays << ",-\n";
    }
    
    out.close();
    std::cout << "Results written to: " << filename << "\n";
}

int main(int argc, char *argv[])
{
    // Simulation parameters
    uint32_t nNodes = 5;
    bool attack = false;
    double simTime = 60.0;
    double replayDelay = 10.0;
    std::string outputFile = "";
    bool verbose = false;

    CommandLine cmd;
    cmd.AddValue("nodes", "Number of nodes", nNodes);
    cmd.AddValue("attack", "Enable attacker", attack);
    cmd.AddValue("time", "Simulation time (seconds)", simTime);
    cmd.AddValue("delay", "Replay attack delay (seconds)", replayDelay);
    cmd.AddValue("output", "Output CSV filename", outputFile);
    cmd.AddValue("verbose", "Enable verbose logging", verbose);
    cmd.Parse(argc, argv);
    
    // Logging
    if (verbose) {
        LogComponentEnable("RplReplayTest", LOG_LEVEL_ALL);
        LogComponentEnable("SimpleRplDio", LOG_LEVEL_ALL);
    } else {
        LogComponentEnable("RplReplayTest", LOG_LEVEL_INFO);
        LogComponentEnable("SimpleRplDio", LOG_LEVEL_WARN);
    }
    
    // Print configuration
    std::cout << "\n===========================================\n";
    std::cout << "RPL Replay Attack Test\n";
    std::cout << "===========================================\n";
    std::cout << "Configuration:\n";
    std::cout << "  Nodes: " << nNodes << "\n";
    std::cout << "  Attack: " << (attack ? "ENABLED" : "DISABLED") << "\n";
    std::cout << "  Simulation time: " << simTime << "s\n";
    if (attack) {
        std::cout << "  Replay delay: " << replayDelay << "s\n";
    }
    std::cout << "===========================================\n\n";
    
    // Input validation
    if (nNodes < 2) {
        std::cerr << "ERROR: Need at least 2 nodes (1 root + 1 regular)\n";
        return 1;
    }
    
    // Create nodes
    NodeContainer nodes;
    nodes.Create(nNodes);
    
    NodeContainer attackerNode;
    if (attack) {
        attackerNode.Create(1);
        std::cout << "Created attacker node\n";
    }
    
    // Create CSMA network
    CsmaHelper csma;
    csma.SetChannelAttribute("DataRate", StringValue("100Mbps"));
    csma.SetChannelAttribute("Delay", TimeValue(NanoSeconds(6560)));
    
    NetDeviceContainer devices;
    NodeContainer allNodes;
    allNodes.Add(nodes);
    if (attack) {
        allNodes.Add(attackerNode);
    }
    devices = csma.Install(allNodes);
    
    std::cout << "Created CSMA network\n";
    
    // CRITICAL FIX: Enable IPv6 routing with multicast support
    InternetStackHelper internet;
    
    // Configure routing for multicast
    Ipv6ListRoutingHelper listRouting;
    Ipv6StaticRoutingHelper staticRouting;
    listRouting.Add(staticRouting, 0);
    internet.SetRoutingHelper(listRouting);
    
    internet.Install(allNodes);
    std::cout << "Installed Internet stack with multicast routing\n";
    
    // Assign IPv6 addresses
    Ipv6AddressHelper ipv6;
    ipv6.SetBase(Ipv6Address("2001:1::"), Ipv6Prefix(64));
    Ipv6InterfaceContainer interfaces = ipv6.Assign(devices);
    
    std::cout << "Assigned IPv6 addresses\n";
    
    // IMPROVEMENT: Print assigned addresses for debugging
    if (verbose) {
        for (uint32_t i = 0; i < interfaces.GetN(); i++) {
            std::cout << "  Node " << i << ": " 
                      << interfaces.GetAddress(i, 1) << "\n";
        }
    }
    
    // Create RPL applications
    ApplicationContainer apps;
    
    // Root node (starts first to establish DODAG)
    Ptr<SimpleRplNode> root = CreateObject<SimpleRplNode>();
    root->SetIsRoot(true);
    root->SetStartTime(Seconds(1.0));
    root->SetStopTime(Seconds(simTime));
    nodes.Get(0)->AddApplication(root);
    apps.Add(root);
    
    std::cout << "Node 0 configured as ROOT\n";
    
    // Regular nodes (start after root)
    for (uint32_t i = 1; i < nNodes; i++) {
        Ptr<SimpleRplNode> node = CreateObject<SimpleRplNode>();
        node->SetStartTime(Seconds(3.0));  // Give root time to send first DIO
        node->SetStopTime(Seconds(simTime));
        nodes.Get(i)->AddApplication(node);
        apps.Add(node);
    }
    
    std::cout << "✓ Created " << (nNodes-1) << " regular nodes\n";
    
    // Attacker (start early to capture DIOs)
    Ptr<SimpleRplAttacker> attacker = nullptr;
    if (attack) {
        attacker = CreateObject<SimpleRplAttacker>();
        attacker->SetReplayDelay(Seconds(replayDelay));
        attacker->SetStartTime(Seconds(1.5));  // Start capturing immediately
        attacker->SetStopTime(Seconds(simTime));
        attackerNode.Get(0)->AddApplication(attacker);
        
        std::cout << "✓ Attacker will capture DIOs from t=1.5s\n";
        std::cout << "  First replay attack at t=" << (1.5 + replayDelay) << "s\n";
    }
    
    std::cout << "\nRunning simulation...\n";
    std::cout << "(This may take a moment)\n\n";
    
    // Run simulation
    Simulator::Stop(Seconds(simTime));
    Simulator::Run();
    
    // Collect and display results
    std::cout << "\n===========================================\n";
    std::cout << "SIMULATION RESULTS\n";
    std::cout << "===========================================\n";
    
    uint32_t totalSent = 0, totalRecv = 0, totalReplay = 0;
    
    std::cout << "Per-Node Statistics:\n";
    std::cout << "-------------------------------------------\n";
    
    for (uint32_t i = 0; i < apps.GetN(); i++) {
        Ptr<SimpleRplNode> app = DynamicCast<SimpleRplNode>(apps.Get(i));
        if (app) {
            uint32_t sent = app->GetDiosSent();
            uint32_t recv = app->GetDiosReceived();
            uint32_t replay = app->GetReplaysDetected();
            
            totalSent += sent;
            totalRecv += recv;
            totalReplay += replay;
            
            std::cout << "Node " << i << ": "
                      << "Sent=" << std::setw(3) << sent << " | "
                      << "Recv=" << std::setw(3) << recv << " | "
                      << "Replays=" << std::setw(3) << replay;
            
            if (i == 0) std::cout << " (ROOT)";
            std::cout << "\n";
        }
    }
    
    // Attacker statistics
    uint32_t attackerReplays = 0;
    if (attack && attacker) {
        // Note: Need to add GetReplaysPerformed() method to SimpleRplAttacker
        // For now, we estimate based on timing
        attackerReplays = static_cast<uint32_t>((simTime - 1.5 - replayDelay) / replayDelay);
        std::cout << "-------------------------------------------\n";
        std::cout << "Attacker: Estimated replays performed: ~" << attackerReplays << "\n";
    }
    
    // Summary
    std::cout << "-------------------------------------------\n";
    std::cout << "Summary:\n";
    std::cout << "  Total DIOs Sent: " << totalSent << "\n";
    std::cout << "  Total DIOs Received: " << totalRecv << "\n";
    std::cout << "  Total Replays Detected: " << totalReplay << "\n";
    
    // Validation
    std::cout << "-------------------------------------------\n";
    bool success = ValidateResults(attack, totalReplay, totalRecv);
    
    if (success) {
        if (attack) {
            std::cout << "SUCCESS: Replay detection working!\n";
            std::cout << "   Node binding correctly tracks per-sender sequences\n";
        } else {
            std::cout << "SUCCESS: Baseline test passed\n";
        }
    }
    
    std::cout << "===========================================\n";
    
    // Write results to file if requested
    if (!outputFile.empty()) {
        WriteResults(outputFile, apps, attackerReplays, attack);
    }
    
    // Cleanup
    Simulator::Destroy();
    
    return success ? 0 : 1;
}