/* -*- Mode:C++; c-file-style:"gnu"; indent-tabs-mode:nil; -*- */
/*
 * Wireless 802.11 Mobile Topology for Assignment
 * DQN-AQM vs baseline AQMs on WiFi AP with mobile stations
 *
 * Parameter sweep:
 *   --nNodes       : total mobile stations (20,40,60,80,100)
 *   --nFlows       : number of flows (10,20,30,40,50)
 *   --pktPerSec    : packets per second per flow (100,200,300,400,500)
 *   --nodeSpeed    : mobile node speed m/s (5,10,15,20,25)
 *   --queueDiscType: DQN, PfifoFast, CoDel, RED, PIE
 */

#pragma clang diagnostic ignored "-Wdelete-non-abstract-non-virtual-dtor"
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/mobility-module.h"
#include "ns3/internet-module.h"
#include "ns3/wifi-module.h"
#include "ns3/applications-module.h"
#include "ns3/traffic-control-module.h"
#include "ns3/flow-monitor-module.h"
#include "ns3/point-to-point-module.h"

using namespace ns3;

int main(int argc, char *argv[]) {

    // Default parameters
    uint32_t nNodes       = 20;       // mobile STA count
    uint32_t nFlows       = 10;       // number of flows
    uint32_t pktPerSec    = 100;      // packets/sec per flow
    double   nodeSpeed    = 5.0;      // m/s
    double   simTime      = 30.0;
    std::string queueDiscType = "PfifoFast";
    uint32_t episode      = 1;
    bool     trainingMode = false;
    uint32_t rngRun       = 1;
    std::string txRange   = "50";     // AP tx range in meters (for coverage area)

    CommandLine cmd;
    cmd.AddValue("nNodes",        "Number of mobile stations",          nNodes);
    cmd.AddValue("nFlows",        "Number of flows",                    nFlows);
    cmd.AddValue("pktPerSec",     "Packets per second per flow",        pktPerSec);
    cmd.AddValue("nodeSpeed",     "Mobile node speed (m/s)",            nodeSpeed);
    cmd.AddValue("simTime",       "Simulation time (s)",                simTime);
    cmd.AddValue("queueDiscType", "AQM type",                           queueDiscType);
    cmd.AddValue("episode",       "DQN episode number",                 episode);
    cmd.AddValue("trainingMode",  "DQN training mode",                  trainingMode);
    cmd.AddValue("RngRun",        "Random seed",                        rngRun);
    cmd.AddValue("txRange",       "AP coverage area (Tx range meters)", txRange);
    cmd.Parse(argc, argv);

    RngSeedManager::SetRun(rngRun);

    double coverageRadius = std::stod(txRange);

    // TCP config
    Config::SetDefault("ns3::TcpL4Protocol::SocketType", StringValue("ns3::TcpBic"));

    // Packet size fixed at 512 bytes (medium)
    uint32_t pktSize = 512;
    // DataRate per flow: pktPerSec * pktSize * 8 bits
    std::string dataRate = std::to_string((uint64_t)pktPerSec * pktSize * 8) + "bps";

    // ============================================================
    // Nodes: 1 AP + nNodes mobile STAs + 1 remote server (p2p)
    // ============================================================
    NodeContainer apNode, serverNode, staNodes;
    apNode.Create(1);
    serverNode.Create(1);
    staNodes.Create(nNodes);

    // P2P link: AP <-> server (wired backbone, 100Mbps, 1ms)
    PointToPointHelper p2p;
    p2p.SetDeviceAttribute("DataRate", StringValue("100Mbps"));
    p2p.SetChannelAttribute("Delay",   StringValue("1ms"));
    NodeContainer p2pPair(apNode.Get(0), serverNode.Get(0));
    NetDeviceContainer p2pDevices = p2p.Install(p2pPair);

    // ============================================================
    // WiFi 802.11n setup
    // ============================================================
    WifiHelper wifi;
    wifi.SetStandard(WIFI_STANDARD_80211n);
    wifi.SetRemoteStationManager("ns3::ConstantRateWifiManager",
                                  "DataMode",    StringValue("HtMcs7"),
                                  "ControlMode", StringValue("HtMcs0"));

    YansWifiChannelHelper wifiChannel;
    wifiChannel.SetPropagationDelay("ns3::ConstantSpeedPropagationDelayModel");
    wifiChannel.AddPropagationLoss("ns3::RangePropagationLossModel",
                                   "MaxRange", DoubleValue(coverageRadius));

    YansWifiPhyHelper wifiPhy;
    wifiPhy.SetChannel(wifiChannel.Create());
    wifiPhy.Set("TxPowerStart", DoubleValue(20.0));
    wifiPhy.Set("TxPowerEnd",   DoubleValue(20.0));

    WifiMacHelper wifiMac;
    Ssid ssid = Ssid("assign-wifi");

    // AP
    wifiMac.SetType("ns3::ApWifiMac", "Ssid", SsidValue(ssid));
    NetDeviceContainer apDevice = wifi.Install(wifiPhy, wifiMac, apNode);

    // STAs
    wifiMac.SetType("ns3::StaWifiMac", "Ssid", SsidValue(ssid),
                    "ActiveProbing", BooleanValue(false));
    NetDeviceContainer staDevices = wifi.Install(wifiPhy, wifiMac, staNodes);

    // ============================================================
    // Mobility: AP fixed at center, STAs use RandomWaypoint
    // ============================================================
    MobilityHelper mobility;

    // AP fixed at origin
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    Ptr<ListPositionAllocator> apPos = CreateObject<ListPositionAllocator>();
    apPos->Add(Vector(0.0, 0.0, 0.0));
    mobility.SetPositionAllocator(apPos);
    mobility.Install(apNode);

    // Server fixed (doesn't matter)
    Ptr<ListPositionAllocator> srvPos = CreateObject<ListPositionAllocator>();
    srvPos->Add(Vector(0.0, 0.0, 0.0));
    mobility.SetPositionAllocator(srvPos);
    mobility.Install(serverNode);

    // STAs: random waypoint within coverage area
    mobility.SetPositionAllocator("ns3::RandomDiscPositionAllocator",
                                   "X",   StringValue("0.0"),
                                   "Y",   StringValue("0.0"),
                                   "Rho", StringValue("ns3::UniformRandomVariable[Min=0|Max=" + std::to_string((int)coverageRadius) + "]"));
    std::string speedStr = "ns3::ConstantRandomVariable[Constant=" + std::to_string(nodeSpeed) + "]";
    mobility.SetMobilityModel("ns3::RandomWaypointMobilityModel",
                               "Speed",  StringValue(speedStr),
                               "Pause",  StringValue("ns3::ConstantRandomVariable[Constant=0.5]"),
                               "PositionAllocator",
                               StringValue("ns3::RandomDiscPositionAllocator"));
    // Re-set allocator for bounds
    ObjectFactory pos;
    pos.SetTypeId("ns3::RandomDiscPositionAllocator");
    pos.Set("X",   StringValue("0.0"));
    pos.Set("Y",   StringValue("0.0"));
    pos.Set("Rho", StringValue("ns3::UniformRandomVariable[Min=0|Max=" + std::to_string((int)coverageRadius) + "]"));
    Ptr<PositionAllocator> posAlloc = pos.Create()->GetObject<PositionAllocator>();
    mobility.SetMobilityModel("ns3::RandomWaypointMobilityModel",
                               "Speed",             StringValue(speedStr),
                               "Pause",             StringValue("ns3::ConstantRandomVariable[Constant=0.5]"),
                               "PositionAllocator", PointerValue(posAlloc));
    mobility.Install(staNodes);

    // ============================================================
    // Internet stack
    // ============================================================
    InternetStackHelper stack;
    stack.InstallAll();

    Ipv4AddressHelper addr;
    addr.SetBase("10.1.1.0", "255.255.255.0");
    Ipv4InterfaceContainer p2pIfaces = addr.Assign(p2pDevices);

    addr.SetBase("10.1.2.0", "255.255.255.0");
    Ipv4InterfaceContainer apIface  = addr.Assign(apDevice);
    Ipv4InterfaceContainer staIfaces = addr.Assign(staDevices);

    Ipv4GlobalRoutingHelper::PopulateRoutingTables();

    // ============================================================
    // AQM on AP's p2p uplink (bottleneck to server)
    // ============================================================
    TrafficControlHelper tch;
    if (queueDiscType == "PfifoFast") {
        tch.SetRootQueueDisc("ns3::PfifoFastQueueDisc");
    } else if (queueDiscType == "CoDel") {
        tch.SetRootQueueDisc("ns3::CoDelQueueDisc");
    } else if (queueDiscType == "RED") {
        tch.SetRootQueueDisc("ns3::RedQueueDisc");
    } else if (queueDiscType == "PIE") {
        Config::SetDefault("ns3::PieQueueDisc::MeanPktSize", UintegerValue(512));
        Config::SetDefault("ns3::PieQueueDisc::DequeueThreshold", UintegerValue(5120));
        tch.SetRootQueueDisc("ns3::PieQueueDisc");
    } else if (queueDiscType == "DQN") {
        Config::SetDefault("ns3::DqnQueueDisc::Episode",      UintegerValue(episode));
        Config::SetDefault("ns3::DqnQueueDisc::TrainingMode", BooleanValue(trainingMode));
        Config::SetDefault("ns3::DqnQueueDisc::BaselineRTT",  UintegerValue(2));
        Config::SetDefault("ns3::DqnQueueDisc::PhysicalDataRate", DataRateValue(DataRate("100Mbps")));
        tch.SetRootQueueDisc("ns3::DqnQueueDisc");
    } else {
        NS_ABORT_MSG("Unknown queueDiscType: " << queueDiscType);
    }
    // Remove any default queue disc before installing ours
    TrafficControlHelper tchClean;
    tchClean.Uninstall(p2pDevices);
    QueueDiscContainer queueDiscs = tch.Install(p2pDevices.Get(0));

    // ============================================================
    // Applications: nFlows UDP flows from STAs to server
    // Distribute flows across STAs evenly
    // Ports 10000+ (IoT range for DQN classification)
    // ============================================================
    Ipv4Address serverAddr = p2pIfaces.GetAddress(1);
    uint32_t flowsToInstall = std::min(nFlows, nNodes);

    for (uint32_t i = 0; i < flowsToInstall; i++) {
        uint16_t port = 10000 + i;
        uint32_t staIdx = i % nNodes;

        // Sender on STA
        OnOffHelper onoff("ns3::UdpSocketFactory",
                          InetSocketAddress(serverAddr, port));
        onoff.SetAttribute("OnTime",    StringValue("ns3::ConstantRandomVariable[Constant=1]"));
        onoff.SetAttribute("OffTime",   StringValue("ns3::ConstantRandomVariable[Constant=0]"));
        onoff.SetAttribute("DataRate",  DataRateValue(DataRate(dataRate)));
        onoff.SetAttribute("PacketSize", UintegerValue(pktSize));

        ApplicationContainer srcApp = onoff.Install(staNodes.Get(staIdx));
        srcApp.Start(Seconds(1.0 + (double)(i % 10) * 0.1));
        srcApp.Stop(Seconds(simTime - 0.5));

        // Sink on server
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
    std::cout << "Running WiFi-mobile simulation..." << std::endl;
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
        totalDelay   += fs.delaySum.GetSeconds();
        totalJitter  += fs.jitterSum.GetSeconds();
        totalRx      += fs.rxPackets;
        totalTx      += fs.txPackets;
        totalLost    += fs.lostPackets;
    }

    double meanDelay  = (totalRx > 0) ? totalDelay / totalRx : 0;
    double meanJitter = (totalRx > 0) ? totalJitter / totalRx : 0;
    double pdr        = (totalTx > 0) ? totalRx / totalTx : 0;
    double pdrLoss    = (totalTx > 0) ? totalLost / totalTx : 0;

    std::cout << "Total throughput: "       << totalThroughput << "Kbps" << std::endl;
    std::cout << "Mean delay of all stats: " << meanDelay       << "s"    << std::endl;
    std::cout << "Mean jitter of all stats: "<< meanJitter      << "s"    << std::endl;
    std::cout << "Packet Delivery Ratio: "  << pdr             << std::endl;
    std::cout << "Packet Drop Ratio: "      << pdrLoss         << std::endl;
    std::cout << "nNodes=" << nNodes << " nFlows=" << nFlows
              << " pktPerSec=" << pktPerSec << " speed=" << nodeSpeed
              << " txRange=" << txRange << " AQM=" << queueDiscType << std::endl;

    Simulator::Destroy();
    return 0;
}
