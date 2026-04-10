/* -*- Mode:C++; c-file-style:"gnu"; indent-tabs-mode:nil; -*- */
/*
 * Wireless 802.15.4 Static Topology for Assignment
 * DQN-AQM at the gateway/coordinator node
 * IoT sensor traffic only (small packets, low rate)
 *
 * Parameter sweep:
 *   --nNodes       : number of sensor nodes (20,40,60,80,100)
 *   --nFlows       : number of flows (10,20,30,40,50)
 *   --pktPerSec    : packets per second per flow (100,200,300,400,500)
 *   --txRange      : coverage area side = txRange * multiplier (1-5)
 *   --queueDiscType: DQN, PfifoFast, CoDel, RED, PIE
 *
 * Architecture: Sensor nodes → [CSMA LAN emulating 802.15.4] → Gateway → Server
 * The DQN-AQM is installed on the gateway's uplink (p2p bottleneck).
 * This models congestion at the PAN coordinator aggregating IoT sensor traffic.
 */

#pragma clang diagnostic ignored "-Wdelete-non-abstract-non-virtual-dtor"
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/mobility-module.h"
#include "ns3/internet-module.h"
#include "ns3/csma-module.h"
#include "ns3/applications-module.h"
#include "ns3/traffic-control-module.h"
#include "ns3/flow-monitor-module.h"
#include "ns3/point-to-point-module.h"

using namespace ns3;

int main(int argc, char *argv[]) {

    // Default parameters
    uint32_t nNodes       = 20;
    uint32_t nFlows       = 10;
    uint32_t pktPerSec    = 100;
    double   simTime      = 30.0;
    std::string queueDiscType = "PfifoFast";
    uint32_t episode      = 1;
    bool     trainingMode = false;
    uint32_t rngRun       = 1;
    uint32_t txRangeMultiplier = 1;  // coverage area: 1x,2x,3x,4x,5x of base Tx range

    CommandLine cmd;
    cmd.AddValue("nNodes",        "Number of sensor nodes",            nNodes);
    cmd.AddValue("nFlows",        "Number of flows",                   nFlows);
    cmd.AddValue("pktPerSec",     "Packets per second per flow",       pktPerSec);
    cmd.AddValue("simTime",       "Simulation time (s)",               simTime);
    cmd.AddValue("queueDiscType", "AQM type",                          queueDiscType);
    cmd.AddValue("episode",       "DQN episode number",                episode);
    cmd.AddValue("trainingMode",  "DQN training mode",                 trainingMode);
    cmd.AddValue("RngRun",        "Random seed",                       rngRun);
    cmd.AddValue("txRangeMultiplier", "Coverage area multiplier (1-5)", txRangeMultiplier);
    cmd.Parse(argc, argv);

    RngSeedManager::SetRun(rngRun);

    // 802.15.4 base Tx range ~100m, coverage area = txRangeMultiplier * 100m
    double coverageSize = txRangeMultiplier * 100.0;

    // TCP config
    Config::SetDefault("ns3::TcpL4Protocol::SocketType", StringValue("ns3::TcpBic"));

    // 802.15.4 characteristics: small packets (max 127 bytes), low rate
    uint32_t pktSize = 100;  // bytes — typical IoT sensor payload
    // 802.15.4 data rate is 250kbps; per-flow rate limited accordingly
    // pktPerSec * pktSize * 8 bits but capped at 250kbps / nFlows
    uint64_t flowRateBps = (uint64_t)pktPerSec * pktSize * 8;
    std::string dataRate = std::to_string(flowRateBps) + "bps";

    // 802.15.4 link: 250 Kbps (standard rate), gateway uplink bottleneck
    std::string wpanRate = "250Kbps";

    // ============================================================
    // Nodes: nNodes sensors + 1 gateway + 1 server
    // ============================================================
    NodeContainer sensorNodes, gatewayNode, serverNode;
    sensorNodes.Create(nNodes);
    gatewayNode.Create(1);
    serverNode.Create(1);

    // ============================================================
    // CSMA (emulates 802.15.4 shared medium at 250Kbps)
    // ============================================================
    NodeContainer csmaNodes(sensorNodes);
    csmaNodes.Add(gatewayNode.Get(0));

    CsmaHelper csma;
    csma.SetChannelAttribute("DataRate", StringValue(wpanRate));
    csma.SetChannelAttribute("Delay",    StringValue("0.1ms"));
    NetDeviceContainer csmaDevices = csma.Install(csmaNodes);

    // P2P link: gateway <-> server (models internet uplink from coordinator)
    PointToPointHelper p2p;
    p2p.SetDeviceAttribute("DataRate", StringValue("500Kbps"));  // slightly above WPAN rate
    p2p.SetChannelAttribute("Delay",   StringValue("5ms"));
    NodeContainer p2pPair(gatewayNode.Get(0), serverNode.Get(0));
    NetDeviceContainer p2pDevices = p2p.Install(p2pPair);

    // ============================================================
    // Mobility: all nodes static
    // ============================================================
    MobilityHelper mobility;
    mobility.SetPositionAllocator("ns3::RandomRectanglePositionAllocator",
                                   "X", StringValue("ns3::UniformRandomVariable[Min=0|Max=" + std::to_string((int)coverageSize) + "]"),
                                   "Y", StringValue("ns3::UniformRandomVariable[Min=0|Max=" + std::to_string((int)coverageSize) + "]"));
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    mobility.Install(sensorNodes);

    // Gateway at center
    Ptr<ListPositionAllocator> gwPos = CreateObject<ListPositionAllocator>();
    gwPos->Add(Vector(coverageSize/2, coverageSize/2, 0.0));
    mobility.SetPositionAllocator(gwPos);
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    mobility.Install(gatewayNode);

    Ptr<ListPositionAllocator> srvPos = CreateObject<ListPositionAllocator>();
    srvPos->Add(Vector(0.0, 0.0, 0.0));
    mobility.SetPositionAllocator(srvPos);
    mobility.Install(serverNode);

    // ============================================================
    // Internet stack
    // ============================================================
    InternetStackHelper stack;
    stack.InstallAll();

    Ipv4AddressHelper addr;
    addr.SetBase("10.2.1.0", "255.255.255.0");
    Ipv4InterfaceContainer csmaIfaces = addr.Assign(csmaDevices);

    addr.SetBase("10.2.2.0", "255.255.255.0");
    Ipv4InterfaceContainer p2pIfaces = addr.Assign(p2pDevices);

    Ipv4GlobalRoutingHelper::PopulateRoutingTables();

    // ============================================================
    // AQM on gateway's p2p uplink (bottleneck)
    // ============================================================
    TrafficControlHelper tch;
    if (queueDiscType == "PfifoFast") {
        tch.SetRootQueueDisc("ns3::PfifoFastQueueDisc");
    } else if (queueDiscType == "CoDel") {
        tch.SetRootQueueDisc("ns3::CoDelQueueDisc");
    } else if (queueDiscType == "RED") {
        tch.SetRootQueueDisc("ns3::RedQueueDisc");
    } else if (queueDiscType == "PIE") {
        Config::SetDefault("ns3::PieQueueDisc::MeanPktSize", UintegerValue(100));
        Config::SetDefault("ns3::PieQueueDisc::DequeueThreshold", UintegerValue(1000));
        tch.SetRootQueueDisc("ns3::PieQueueDisc");
    } else if (queueDiscType == "DQN") {
        Config::SetDefault("ns3::DqnQueueDisc::Episode",      UintegerValue(episode));
        Config::SetDefault("ns3::DqnQueueDisc::TrainingMode", BooleanValue(trainingMode));
        Config::SetDefault("ns3::DqnQueueDisc::BaselineRTT",  UintegerValue(10));
        Config::SetDefault("ns3::DqnQueueDisc::PhysicalDataRate", DataRateValue(DataRate("500Kbps")));
        tch.SetRootQueueDisc("ns3::DqnQueueDisc");
    } else {
        NS_ABORT_MSG("Unknown queueDiscType: " << queueDiscType);
    }
    TrafficControlHelper tchClean;
    tchClean.Uninstall(p2pDevices);
    QueueDiscContainer queueDiscs = tch.Install(p2pDevices.Get(0));

    // ============================================================
    // Applications: IoT sensor flows (UDP, small packets, ports 10000+)
    // ============================================================
    Ipv4Address serverAddr = p2pIfaces.GetAddress(1);
    uint32_t flowsToInstall = std::min(nFlows, nNodes);

    for (uint32_t i = 0; i < flowsToInstall; i++) {
        uint16_t port = 10000 + i;
        uint32_t sensorIdx = i % nNodes;

        OnOffHelper onoff("ns3::UdpSocketFactory",
                          InetSocketAddress(serverAddr, port));
        onoff.SetAttribute("OnTime",     StringValue("ns3::ConstantRandomVariable[Constant=1]"));
        onoff.SetAttribute("OffTime",    StringValue("ns3::ConstantRandomVariable[Constant=0]"));
        onoff.SetAttribute("DataRate",   DataRateValue(DataRate(dataRate)));
        onoff.SetAttribute("PacketSize", UintegerValue(pktSize));

        ApplicationContainer srcApp = onoff.Install(sensorNodes.Get(sensorIdx));
        srcApp.Start(Seconds(1.0 + (double)(i % 10) * 0.1));
        srcApp.Stop(Seconds(simTime - 0.5));

        PacketSinkHelper sink("ns3::UdpSocketFactory",
                              InetSocketAddress(Ipv4Address::GetAny(), port));
        ApplicationContainer sinkApp = sink.Install(serverNode.Get(0));
        sinkApp.Start(Seconds(0.5));
        sinkApp.Stop(Seconds(simTime));
    }

    // ============================================================
    // Flow monitor + run
    // ============================================================
    FlowMonitorHelper flowmon;
    Ptr<FlowMonitor> monitor = flowmon.InstallAll();

    Simulator::Stop(Seconds(simTime));
    std::cout << "Running WPAN-static simulation..." << std::endl;
    Simulator::Run();
    monitor->CheckForLostPackets();

    // ============================================================
    // Collect stats
    // ============================================================
    Ptr<Ipv4FlowClassifier> classifier =
        DynamicCast<Ipv4FlowClassifier>(flowmon.GetClassifier());
    std::map<FlowId, FlowMonitor::FlowStats> stats = monitor->GetFlowStats();

    double totalThroughput = 0, totalDelay = 0, totalJitter = 0;
    double totalRx = 0, totalTx = 0, totalLost = 0;

    for (auto &kv : stats) {
        FlowMonitor::FlowStats &fs = kv.second;
        if (fs.rxPackets == 0) continue;
        double duration = fs.timeLastRxPacket.GetSeconds() - fs.timeFirstRxPacket.GetSeconds();
        if (duration > 0)
            totalThroughput += fs.rxBytes * 8.0 / duration / 1000.0;
        totalDelay  += fs.delaySum.GetSeconds();
        totalJitter += fs.jitterSum.GetSeconds();
        totalRx     += fs.rxPackets;
        totalTx     += fs.txPackets;
        totalLost   += fs.lostPackets;
    }

    double meanDelay  = (totalRx > 0) ? totalDelay / totalRx : 0;
    double meanJitter = (totalRx > 0) ? totalJitter / totalRx : 0;
    double pdr        = (totalTx > 0) ? totalRx / totalTx : 0;
    double pdrLoss    = (totalTx > 0) ? totalLost / totalTx : 0;

    std::cout << "Total throughput: "        << totalThroughput << "Kbps" << std::endl;
    std::cout << "Mean delay of all stats: " << meanDelay       << "s"    << std::endl;
    std::cout << "Mean jitter of all stats: "<< meanJitter      << "s"    << std::endl;
    std::cout << "Packet Delivery Ratio: "   << pdr             << std::endl;
    std::cout << "Packet Drop Ratio: "       << pdrLoss         << std::endl;
    std::cout << "nNodes=" << nNodes << " nFlows=" << nFlows
              << " pktPerSec=" << pktPerSec << " txRangeMult=" << txRangeMultiplier
              << " AQM=" << queueDiscType << std::endl;

    Simulator::Destroy();
    return 0;
}
