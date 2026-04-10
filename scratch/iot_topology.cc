/* -*- Mode:C++; c-file-style:"gnu"; indent-tabs-mode:nil; -*- */
/*
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation;
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 *
 * Original Author: Minsu Kim <minsu1.kim@ryerson.ca>
 *
 * Enhanced with Multi-Class Traffic-Aware DQN-AQM
 * Ported to ns-3.42 API
 */


#pragma clang diagnostic ignored "-Wdelete-non-abstract-non-virtual-dtor"
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/mobility-module.h"
#include "ns3/constant-position-mobility-model.h"
#include "ns3/yans-wifi-helper.h"
#include "ns3/ssid.h"
#include "ns3/internet-module.h"
#include "ns3/csma-module.h"
#include "ns3/applications-module.h"
#include "ns3/traffic-control-module.h"
#include "ns3/flow-monitor-module.h"
#include "ns3/point-to-point-module.h"

#include <iostream>

using namespace ns3;


double global_start_time;
double global_stop_time;
double sink_start_time;
double sink_stop_time;
double client_start_time;
double client_stop_time;
bool burst_mode;

Ptr<PacketSink> global_sink;
uint64_t global_lastTotalRx = 0;

QueueDiscContainer queueDiscs;

// Traffic class port ranges:
//   Video:    20000-20999
//   File:     30000-30999
//   IoT:      10000-10999
//   Web:      40000-40999

void PrintCurrentQueueSize() {
	std::cout << queueDiscs.Get(0)->GetNPackets() << std::endl;
	Simulator::Schedule (MilliSeconds (1), &PrintCurrentQueueSize);
}

// Calculate Throughput (Byte per second)
void CalculateThroughput () {
	Time now = Simulator::Now ();
	double cur = (global_sink->GetTotalRx () - global_lastTotalRx);
	std::cout << now.GetSeconds() << "s: \t" << cur << "Byte/s" << std::endl;
	global_lastTotalRx = global_sink->GetTotalRx ();
	Simulator::Schedule (Seconds (1), &CalculateThroughput);

}


// Trace sojourn time in queue
void SojournTimeTrace (Time sojournTime) {
	std::cout << "Sojourn time " << sojournTime.ToDouble (Time::MS) << "ms" << std::endl;
}

// Configure Application on TCP or UDP
void ConfigureApplication (uint16_t port, std::string socket_factory, Ptr<Node> src_node, Ptr<Node> sink_node, uint32_t active_time, uint32_t sleep_time, uint32_t mean_data_rate, uint32_t peak_mean_rate, uint32_t avg_pkt_size, Ipv4Address dst_interface) {

	OnOffHelper clientHelper (socket_factory, Address ());

	if (active_time == 1) {
	clientHelper.SetAttribute ("OnTime", StringValue ("ns3::ConstantRandomVariable[Constant=1]"));
	}
	else if (active_time == 2) {
	clientHelper.SetAttribute ("OnTime", StringValue ("ns3::ConstantRandomVariable[Constant=2]"));
	}
	else if (active_time == 3) {
	clientHelper.SetAttribute ("OnTime", StringValue ("ns3::ConstantRandomVariable[Constant=8]"));
	}
	else if (active_time == 4) {
	clientHelper.SetAttribute ("OnTime", StringValue ("ns3::ConstantRandomVariable[Constant=25]"));
	}
	else if (active_time == 5) {
	clientHelper.SetAttribute ("OnTime", StringValue ("ns3::ConstantRandomVariable[Constant=34]"));
	}


	if (sleep_time == 1) {
	clientHelper.SetAttribute ("OffTime", StringValue ("ns3::ConstantRandomVariable[Constant=4]"));
	}
	else if (sleep_time == 2) {
	clientHelper.SetAttribute ("OffTime", StringValue ("ns3::ConstantRandomVariable[Constant=66]"));
	}
	else if (sleep_time == 3) {
	clientHelper.SetAttribute ("OffTime", StringValue ("ns3::ConstantRandomVariable[Constant=241]"));
	}
	else if (sleep_time == 4) {
	clientHelper.SetAttribute ("OffTime", StringValue ("ns3::ConstantRandomVariable[Constant=7985]"));
	}
	else if (sleep_time == 5) {
	clientHelper.SetAttribute ("OffTime", StringValue ("ns3::ConstantRandomVariable[Constant=24832]"));
	}
	else if (sleep_time == 0) {
	clientHelper.SetAttribute ("OffTime", StringValue ("ns3::ConstantRandomVariable[Constant=0]"));
	}

	if (burst_mode == true) {
		std::string burst_data_rate = std::to_string(mean_data_rate * peak_mean_rate) + "Bps";
		clientHelper.SetAttribute ("DataRate", DataRateValue (DataRate (burst_data_rate)));
	}
	else {
		std::string data_rate = std::to_string(mean_data_rate) + "Bps";
		clientHelper.SetAttribute ("DataRate", DataRateValue (DataRate (data_rate)));
	}

	clientHelper.SetAttribute ("PacketSize", UintegerValue (avg_pkt_size));

	// To differentiate each applications starting time
	double min = 0.0;
	double max = 3.0;
	Ptr<UniformRandomVariable> x = CreateObject<UniformRandomVariable> ();
	x->SetAttribute ("Min", DoubleValue (min));
	x->SetAttribute ("Max", DoubleValue (max));
	double differ_value = x->GetValue ();

	ApplicationContainer clientApp;
	AddressValue remoteAddress (InetSocketAddress (dst_interface, port));
	clientHelper.SetAttribute ("Remote", remoteAddress);
	clientApp.Add (clientHelper.Install (src_node));
	clientApp.Start (Seconds (client_start_time + differ_value));
	clientApp.Stop (Seconds (client_stop_time));

	if (socket_factory.compare("ns3::TcpSocketFactory") == 0) {
    PacketSinkHelper sinkHelper ("ns3::TcpSocketFactory", InetSocketAddress (Ipv4Address::GetAny(), port));
    ApplicationContainer sinkApps = sinkHelper.Install (sink_node);
    sinkApps.Start (Seconds (sink_start_time));
    sinkApps.Stop (Seconds (sink_stop_time));
  }

}



// Overload: configure application with explicit start/stop times
void ConfigureApplicationTimed (uint16_t port, std::string socket_factory, Ptr<Node> src_node, Ptr<Node> sink_node, uint32_t active_time, uint32_t sleep_time, uint32_t mean_data_rate, uint32_t peak_mean_rate, uint32_t avg_pkt_size, Ipv4Address dst_interface, double app_start, double app_stop) {

	OnOffHelper clientHelper (socket_factory, Address ());

	if (active_time == 1) clientHelper.SetAttribute ("OnTime", StringValue ("ns3::ConstantRandomVariable[Constant=1]"));
	else if (active_time == 2) clientHelper.SetAttribute ("OnTime", StringValue ("ns3::ConstantRandomVariable[Constant=2]"));
	else if (active_time == 3) clientHelper.SetAttribute ("OnTime", StringValue ("ns3::ConstantRandomVariable[Constant=8]"));
	else if (active_time == 4) clientHelper.SetAttribute ("OnTime", StringValue ("ns3::ConstantRandomVariable[Constant=25]"));
	else if (active_time == 5) clientHelper.SetAttribute ("OnTime", StringValue ("ns3::ConstantRandomVariable[Constant=34]"));

	if (sleep_time == 0) clientHelper.SetAttribute ("OffTime", StringValue ("ns3::ConstantRandomVariable[Constant=0]"));
	else if (sleep_time == 1) clientHelper.SetAttribute ("OffTime", StringValue ("ns3::ConstantRandomVariable[Constant=4]"));
	else if (sleep_time == 2) clientHelper.SetAttribute ("OffTime", StringValue ("ns3::ConstantRandomVariable[Constant=66]"));

	if (burst_mode == true) {
		std::string burst_data_rate = std::to_string(mean_data_rate * peak_mean_rate) + "Bps";
		clientHelper.SetAttribute ("DataRate", DataRateValue (DataRate (burst_data_rate)));
	} else {
		std::string data_rate = std::to_string(mean_data_rate) + "Bps";
		clientHelper.SetAttribute ("DataRate", DataRateValue (DataRate (data_rate)));
	}
	clientHelper.SetAttribute ("PacketSize", UintegerValue (avg_pkt_size));

	ApplicationContainer clientApp;
	AddressValue remoteAddress (InetSocketAddress (dst_interface, port));
	clientHelper.SetAttribute ("Remote", remoteAddress);
	clientApp.Add (clientHelper.Install (src_node));
	clientApp.Start (Seconds (app_start));
	clientApp.Stop (Seconds (app_stop));

	if (socket_factory.compare("ns3::TcpSocketFactory") == 0) {
		PacketSinkHelper sinkHelper ("ns3::TcpSocketFactory", InetSocketAddress (Ipv4Address::GetAny(), port));
		ApplicationContainer sinkApps = sinkHelper.Install (sink_node);
		sinkApps.Start (Seconds (0.0));
		sinkApps.Stop (Seconds (app_stop + 1.0));
	}
}

int main (int argc, char *argv[]) {

  // IoT traffic parameters (small periodic packets)
  uint32_t mean_rate_1 = 462;	// Bps
  uint32_t mean_rate_2 = 2461;
  uint32_t mean_rate_3 = 11388;

  uint32_t peak_mean_rate_1 = 11;
  uint32_t peak_mean_rate_2 = 66;

  uint32_t avg_pktSize_1 = 94;
  uint32_t avg_pktSize_2 = 144;
  uint32_t avg_pktSize_3 = 234;
  uint32_t avg_pktSize_4 = 327;
  uint32_t avg_pktSize_5 = 699;

  // Video streaming parameters (CBR/VBR UDP, high rate, large packets)
  uint32_t video_mean_rate = 50000;   // ~400 Kbps
  uint32_t video_peak_rate = 3;
  uint32_t video_pkt_size = 1200;

  // File download parameters (TCP bulk, sustained high rate)
  uint32_t file_mean_rate = 62500;    // ~500 Kbps
  uint32_t file_peak_rate = 2;
  uint32_t file_pkt_size = 1400;

  // Web browsing parameters (ON/OFF HTTP, bursty but substantial)
  uint32_t web_mean_rate = 37500;     // ~300 Kbps
  uint32_t web_peak_rate = 4;
  uint32_t web_pkt_size = 512;


	global_start_time = 0.0;
	global_stop_time = 10;

	burst_mode = true;

	std::string p2p_data_rate = "3Mbps";
	std::string csma_data_rate = "100Mbps";

	std::string p2p_delay = "10ms";
	std::string csma_delay = "0ms";

	/* DQN queuing discipline parameters*/
	uint32_t n_iot_group = 1;
	uint32_t n_non_iot_group = 1;
	uint32_t episode = 1;
	bool training_mode = true;
	uint32_t dq_threshold = 2000;
	bool status_trigger = false;
	double rewards_weight = 0.5;
	double update_period = 0.001;

	// Number of nodes per new traffic class
	uint32_t n_video = 2;
	uint32_t n_file = 3;
	uint32_t n_web = 3;

	std::string queueDiscType = "PfifoFast";
	bool nonstationary = false;


  CommandLine cmd;
  cmd.AddValue ("queueDiscType", "Set Queue Discipline Type", queueDiscType);
  cmd.AddValue ("n_iot_group", "Set number of groups for IoT devices", n_iot_group);
  cmd.AddValue ("n_non_iot_group", "Set number of groups for Non-IoT devices", n_non_iot_group);
  cmd.AddValue ("simulationTime", "Set simulation time (seconds)", global_stop_time);
	cmd.AddValue ("episode", "Set N th episode for deep q learning", episode);
	cmd.AddValue ("data_rate", "Data rate for link to cloud gateway", p2p_data_rate);
	cmd.AddValue ("delay", "Delay of link to cloud gateway", p2p_delay);
	cmd.AddValue ("burst_mode", "Set burst mode in the simulation", burst_mode);
	cmd.AddValue ("training_mode", "Set if it is training mode or testing mode", training_mode);
	cmd.AddValue ("dq_threshold", "Threshold for dequeue rate", dq_threshold);
	cmd.AddValue ("status_trigger", "Show status of queue in std output", status_trigger);
	cmd.AddValue ("rewards_weight", "Set weight for trade-off between delay and drop-rate", rewards_weight);
	cmd.AddValue ("update_period", "Set period for selecting an action", update_period);
	cmd.AddValue ("n_video", "Number of video streaming nodes", n_video);
	cmd.AddValue ("n_file", "Number of file download nodes", n_file);
	cmd.AddValue ("n_web", "Number of web browsing nodes", n_web);
	cmd.AddValue ("nonstationary", "Enable non-stationary traffic (phases change mid-sim)", nonstationary);

	cmd.Parse(argc, argv);

	// Set Simulation Time
	sink_start_time = global_start_time;
	sink_stop_time = global_stop_time + 0.1;
	client_start_time = sink_start_time + 0.1;
	client_stop_time = global_stop_time - 0.1;

	// Set TCP Congestion Algorithm
	Config::SetDefault ("ns3::TcpL4Protocol::SocketType", StringValue ("ns3::TcpBic"));
	Config::SetDefault ("ns3::TcpL4Protocol::RecoveryType", StringValue ("ns3::TcpPrrRecovery"));


	// Create Nodes
	// Original: 1 + (2*n_non_iot) + (21*n_iot) + 2 csma + 1 edge
	// Added:    n_video + n_file + n_web
	uint32_t n_extra = n_video + n_file + n_web;
  NodeContainer nodes;
  nodes.Create(1+(2*n_non_iot_group)+(21*n_iot_group) + 2 + 1 + n_extra);

	uint32_t last_node = 2*n_non_iot_group + 21*n_iot_group + 2 + 1 + n_extra;

  Names::Add ("edge_device", nodes.Get (last_node));

	NodeContainer p2pNodes;
	p2pNodes = NodeContainer (nodes.Get(last_node), nodes.Get(last_node - 1));

	std::string node_name;

  NodeContainer wifiApNode = nodes.Get(last_node);

  NodeContainer wifiStaNodes;
	for (uint32_t i = 0; i < 21*n_iot_group; i++) {
		node_name = "iot_wifiStaNode(" + std::to_string(i) + ")";

		wifiStaNodes.Add(nodes.Get(i));
  	Names::Add (node_name, nodes.Get (i));
	}
	for (uint32_t i = 0; i < 2 * n_non_iot_group; i++) {
		node_name = "non_iot_wifiStaNode(" + std::to_string(i) + ")";

		wifiStaNodes.Add(nodes.Get((21*n_iot_group) + i));
  	Names::Add (node_name, nodes.Get ((21*n_iot_group) + i));
	}

	// Add new traffic class nodes as WiFi STAs
	uint32_t extra_base = 21*n_iot_group + 2*n_non_iot_group;
	for (uint32_t i = 0; i < n_video; i++) {
		node_name = "video_node(" + std::to_string(i) + ")";
		wifiStaNodes.Add(nodes.Get(extra_base + i));
		Names::Add(node_name, nodes.Get(extra_base + i));
	}
	for (uint32_t i = 0; i < n_file; i++) {
		node_name = "file_node(" + std::to_string(i) + ")";
		wifiStaNodes.Add(nodes.Get(extra_base + n_video + i));
		Names::Add(node_name, nodes.Get(extra_base + n_video + i));
	}
	for (uint32_t i = 0; i < n_web; i++) {
		node_name = "web_node(" + std::to_string(i) + ")";
		wifiStaNodes.Add(nodes.Get(extra_base + n_video + n_file + i));
		Names::Add(node_name, nodes.Get(extra_base + n_video + n_file + i));
	}

	NodeContainer csmaNodes;
	csmaNodes.Add (nodes.Get(last_node - 2));
	csmaNodes.Add (nodes.Get(last_node - 3));
	csmaNodes.Add (nodes.Get(last_node - 1));


	// Set Channels
	// p2p Channel
	PointToPointHelper p2p;
	p2p.SetDeviceAttribute ("DataRate", StringValue (p2p_data_rate));
	p2p.SetChannelAttribute ("Delay", StringValue (p2p_delay));

	NetDeviceContainer p2pDevices;
	p2pDevices = p2p.Install (p2pNodes);

	// csma Channel
	CsmaHelper csma;
	csma.SetChannelAttribute ("DataRate", StringValue (csma_data_rate));
	csma.SetChannelAttribute ("Delay", StringValue (csma_delay));

	NetDeviceContainer csmaDevices;
	csmaDevices = csma.Install (csmaNodes);


	// Wifi Channel
	WifiMacHelper wifiMac;
  WifiHelper wifiHelper;
  wifiHelper.SetStandard (WIFI_STANDARD_80211n);

  /* Set up Legacy Channel */
  YansWifiChannelHelper wifiChannel;
  wifiChannel.SetPropagationDelay ("ns3::ConstantSpeedPropagationDelayModel");
  wifiChannel.AddPropagationLoss ("ns3::FriisPropagationLossModel", "Frequency", DoubleValue (5e9));

	/* Setup Physical Layer */
  YansWifiPhyHelper wifiPhy;
  wifiPhy.SetChannel (wifiChannel.Create ());
  wifiPhy.Set ("ChannelSettings", StringValue ("{0, 0, BAND_5GHZ, 0}"));
  wifiPhy.Set ("TxPowerStart", DoubleValue (10.0));
  wifiPhy.Set ("TxPowerEnd", DoubleValue (10.0));
  wifiPhy.Set ("TxPowerLevels", UintegerValue (1));
  wifiPhy.Set ("TxGain", DoubleValue (0));
  wifiPhy.Set ("RxGain", DoubleValue (0));
  wifiPhy.Set ("RxNoiseFigure", DoubleValue (10));
  wifiPhy.Set ("CcaEdThreshold", DoubleValue (-79));
  wifiPhy.Set ("RxSensitivity", DoubleValue (-79 + 3));
  wifiHelper.SetRemoteStationManager ("ns3::ConstantRateWifiManager",
                                     "DataMode", StringValue ("HtMcs7"),
                                     "ControlMode", StringValue ("HtMcs0"));

	/* Configure AP */
  Ssid ssid = Ssid ("network");
  wifiMac.SetType ("ns3::ApWifiMac", "Ssid", SsidValue(ssid), "BeaconGeneration", BooleanValue (true));
  NetDeviceContainer apDevice;
  apDevice = wifiHelper.Install (wifiPhy, wifiMac, wifiApNode);

	/* Configure STA */
	wifiMac.SetType ("ns3::StaWifiMac", "Ssid", SsidValue(ssid), "ActiveProbing", BooleanValue (false));
  NetDeviceContainer staDevices;
  staDevices = wifiHelper.Install (wifiPhy, wifiMac, wifiStaNodes);


	MobilityHelper mobility;
	Ptr<ListPositionAllocator> positionAlloc = CreateObject<ListPositionAllocator>();

	double base_location = wifiStaNodes.GetN();

	const double pi = 3.1415926535897;
	double slice = 2 * pi / base_location;

	for (int i = 0; i < (int)base_location; i++) {
		double angle = slice * i;
		double x = 0 + 30 * std::cos(angle);
		double y = 0 + 30 * std::sin(angle);

		positionAlloc->Add (Vector (x, y, 0.0));
	}
	mobility.SetPositionAllocator (positionAlloc);

	mobility.SetMobilityModel ("ns3::ConstantPositionMobilityModel");
	mobility.Install (wifiStaNodes);

	mobility.SetPositionAllocator ("ns3::GridPositionAllocator", "MinX", DoubleValue (0.0), "MinY", DoubleValue (0.0), "GridWidth", UintegerValue (base_location), "LayoutType", StringValue ("RowFirst"));
	mobility.SetMobilityModel ("ns3::ConstantPositionMobilityModel");
	mobility.Install (wifiApNode);

	mobility.SetPositionAllocator ("ns3::GridPositionAllocator", "MinX", DoubleValue (-20.0), "MinY", DoubleValue (80.0), "DeltaX", DoubleValue (40.0), "DeltaY", DoubleValue (0.0), "GridWidth", UintegerValue (base_location), "LayoutType", StringValue ("RowFirst"));
	mobility.Install (csmaNodes);

	mobility.SetPositionAllocator ("ns3::GridPositionAllocator", "MinX", DoubleValue (0.0), "MinY", DoubleValue (50.0), "GridWidth", UintegerValue (base_location), "LayoutType", StringValue ("RowFirst"));
	mobility.SetMobilityModel ("ns3::ConstantPositionMobilityModel");
	mobility.Install (csmaNodes.Get(2));

	// Install Internet Stacks
  InternetStackHelper stack;
	stack.InstallAll();


	// Set Queueing Discipline
	TrafficControlHelper tch;

	if (queueDiscType == "PfifoFast") {
		tch.SetRootQueueDisc ("ns3::PfifoFastQueueDisc");

	}
	else if (queueDiscType == "RED") {
		tch.SetRootQueueDisc ("ns3::RedQueueDisc");
	}
	else if (queueDiscType == "ARED") {
		tch.SetRootQueueDisc ("ns3::RedQueueDisc");
	}
	else if (queueDiscType == "CoDel") {
		tch.SetRootQueueDisc ("ns3::CoDelQueueDisc");
	}
	else if (queueDiscType == "FqCoDel") {
		tch.SetRootQueueDisc ("ns3::FqCoDelQueueDisc");
	}
	else if (queueDiscType == "PIE") {
		tch.SetRootQueueDisc ("ns3::PieQueueDisc");

		Config::SetDefault ("ns3::PieQueueDisc::MeanPktSize", UintegerValue(350));
		Config::SetDefault ("ns3::PieQueueDisc::DequeueThreshold", UintegerValue(3500));
	}
	else if (queueDiscType == "DQN") {
    tch.SetRootQueueDisc ("ns3::DqnQueueDisc");
    Config::SetDefault ("ns3::DqnQueueDisc::Episode", UintegerValue (episode));
    Config::SetDefault ("ns3::DqnQueueDisc::PhysicalDataRate", DataRateValue (p2p_data_rate));
		uint32_t dqn_rtt = std::stoi(p2p_delay.substr(0, p2p_delay.size()-2)) * 2;
    Config::SetDefault ("ns3::DqnQueueDisc::BaselineRTT", UintegerValue (dqn_rtt));
    Config::SetDefault ("ns3::DqnQueueDisc::TrainingMode", BooleanValue (training_mode));
    Config::SetDefault ("ns3::DqnQueueDisc::IotGroup", UintegerValue (n_iot_group));
		Config::SetDefault ("ns3::DqnQueueDisc::DequeueThreshold", UintegerValue (dq_threshold));
		Config::SetDefault ("ns3::DqnQueueDisc::StatusTrigger", BooleanValue (status_trigger));
    Config::SetDefault ("ns3::DqnQueueDisc::RewardsWeight", DoubleValue (rewards_weight));
    Config::SetDefault ("ns3::DqnQueueDisc::UpdatePeriod", TimeValue (Seconds(update_period)));
  }
	else {
		NS_ABORT_MSG ("--queueDiscType not valid");
	}

	queueDiscs = tch.Install (p2pDevices.Get(0));


	// Set IP Addresses
  Ipv4AddressHelper address;

	address.SetBase("163.152.0.0", "255.255.0.0");
	Ipv4InterfaceContainer p2pInterfaces;
	p2pInterfaces = address.Assign(p2pDevices);

	Ipv4InterfaceContainer csmaInterfaces;
	csmaInterfaces = address.Assign(csmaDevices);

	address.SetBase("10.16.0.0", "255.255.0.0");
	Ipv4InterfaceContainer staInterfaces;
	staInterfaces = address.Assign(staDevices);
	Ipv4InterfaceContainer apInterfaces;
	apInterfaces = address.Assign(apDevice);


	// Set up the routing
	Ipv4GlobalRoutingHelper::PopulateRoutingTables();



	// ============================================================
	// Configure IoT device applications (ports 10000-10999)
	// Small periodic packets, TCP & UDP mix
	// ============================================================
	for (uint32_t i = 0; i < 21*n_iot_group; i = i+21) {
		ConfigureApplication (i+10000, "ns3::TcpSocketFactory", wifiStaNodes.Get(i), csmaNodes.Get(0), 1, 1, mean_rate_1, peak_mean_rate_1, avg_pktSize_1, csmaInterfaces.GetAddress (0));
		ConfigureApplication (i+10001, "ns3::TcpSocketFactory", wifiStaNodes.Get(i+1), csmaNodes.Get(0), 1, 1, mean_rate_1, peak_mean_rate_1, avg_pktSize_2, csmaInterfaces.GetAddress (0));
		ConfigureApplication (i+10002, "ns3::UdpSocketFactory", wifiStaNodes.Get(i+2), csmaNodes.Get(1), 1, 1, mean_rate_2, peak_mean_rate_2, avg_pktSize_4, csmaInterfaces.GetAddress (1));
		ConfigureApplication (i+10003, "ns3::UdpSocketFactory", wifiStaNodes.Get(i+3), csmaNodes.Get(1), 2, 2, mean_rate_1, peak_mean_rate_1, avg_pktSize_1, csmaInterfaces.GetAddress (1));
		ConfigureApplication (i+10004, "ns3::UdpSocketFactory", wifiStaNodes.Get(i+4), csmaNodes.Get(1), 4, 1, mean_rate_2, peak_mean_rate_1, avg_pktSize_4, csmaInterfaces.GetAddress (1));
		ConfigureApplication (i+10005, "ns3::UdpSocketFactory", wifiStaNodes.Get(i+5), csmaNodes.Get(1), 1, 1, mean_rate_1, peak_mean_rate_2, avg_pktSize_2, csmaInterfaces.GetAddress (1));
		ConfigureApplication (i+10006, "ns3::UdpSocketFactory", wifiStaNodes.Get(i+6), csmaNodes.Get(1), 3, 2, mean_rate_1, peak_mean_rate_1, avg_pktSize_2, csmaInterfaces.GetAddress (1));
		ConfigureApplication (i+10007, "ns3::UdpSocketFactory", wifiStaNodes.Get(i+7), csmaNodes.Get(1), 1, 1, mean_rate_1, peak_mean_rate_1, avg_pktSize_1, csmaInterfaces.GetAddress (1));
		ConfigureApplication (i+10008, "ns3::TcpSocketFactory", wifiStaNodes.Get(i+8), csmaNodes.Get(0), 5, 1, mean_rate_3, peak_mean_rate_1, avg_pktSize_4, csmaInterfaces.GetAddress (0));
		ConfigureApplication (i+10009, "ns3::TcpSocketFactory", wifiStaNodes.Get(i+9), csmaNodes.Get(0), 2, 3, mean_rate_1, peak_mean_rate_1, avg_pktSize_2, csmaInterfaces.GetAddress (0));
		ConfigureApplication (i+10010, "ns3::TcpSocketFactory", wifiStaNodes.Get(i+10), csmaNodes.Get(0), 2, 2, mean_rate_1, peak_mean_rate_1, avg_pktSize_1, csmaInterfaces.GetAddress (0));
		ConfigureApplication (i+10011, "ns3::TcpSocketFactory", wifiStaNodes.Get(i+11), csmaNodes.Get(0), 2, 1, mean_rate_3, peak_mean_rate_1, avg_pktSize_3, csmaInterfaces.GetAddress (0));
		ConfigureApplication (i+10012, "ns3::TcpSocketFactory", wifiStaNodes.Get(i+12), csmaNodes.Get(0), 5, 1, mean_rate_2, peak_mean_rate_1, avg_pktSize_3, csmaInterfaces.GetAddress (0));
		ConfigureApplication (i+10013, "ns3::TcpSocketFactory", wifiStaNodes.Get(i+13), csmaNodes.Get(0), 2, 1, mean_rate_1, peak_mean_rate_1, avg_pktSize_3, csmaInterfaces.GetAddress (0));
		ConfigureApplication (i+10014, "ns3::TcpSocketFactory", wifiStaNodes.Get(i+14), csmaNodes.Get(0), 3, 1, mean_rate_1, peak_mean_rate_1, avg_pktSize_3, csmaInterfaces.GetAddress (0));
		ConfigureApplication (i+10015, "ns3::TcpSocketFactory", wifiStaNodes.Get(i+15), csmaNodes.Get(0), 4, 5, mean_rate_1, peak_mean_rate_1, avg_pktSize_2, csmaInterfaces.GetAddress (0));
		ConfigureApplication (i+10016, "ns3::TcpSocketFactory", wifiStaNodes.Get(i+16), csmaNodes.Get(0), 2, 1, mean_rate_1, peak_mean_rate_2, avg_pktSize_2, csmaInterfaces.GetAddress (0));
		ConfigureApplication (i+10017, "ns3::TcpSocketFactory", wifiStaNodes.Get(i+17), csmaNodes.Get(0), 1, 1, mean_rate_1, peak_mean_rate_1, avg_pktSize_1, csmaInterfaces.GetAddress (0));
		ConfigureApplication (i+10018, "ns3::TcpSocketFactory", wifiStaNodes.Get(i+18), csmaNodes.Get(0), 1, 1, mean_rate_1, peak_mean_rate_2, avg_pktSize_2, csmaInterfaces.GetAddress (0));
		ConfigureApplication (i+10019, "ns3::TcpSocketFactory", wifiStaNodes.Get(i+19), csmaNodes.Get(0), 2, 1, mean_rate_1, peak_mean_rate_1, avg_pktSize_3, csmaInterfaces.GetAddress (0));
		ConfigureApplication (i+10020, "ns3::TcpSocketFactory", wifiStaNodes.Get(i+20), csmaNodes.Get(0), 1, 2, mean_rate_1, peak_mean_rate_1, avg_pktSize_1, csmaInterfaces.GetAddress (0));
	}

	// Original non-IoT (kept on ports 50000+)
	for (uint32_t i = 0; i < 2 * n_non_iot_group; i = i+2) {
		ConfigureApplication (i+50001, "ns3::UdpSocketFactory", wifiStaNodes.Get((21*n_iot_group) + i), csmaNodes.Get(1), 2, 1, mean_rate_3, peak_mean_rate_2, avg_pktSize_5, csmaInterfaces.GetAddress (1));
		ConfigureApplication (i+50002, "ns3::UdpSocketFactory", wifiStaNodes.Get((21*n_iot_group) + i+1), csmaNodes.Get(1), 1, 1, mean_rate_2, peak_mean_rate_2, avg_pktSize_4, csmaInterfaces.GetAddress (1));
	}

	// ============================================================
	// Video Streaming applications (ports 20000-20999)
	// CBR/VBR UDP flows — high rate, large packets, delay-sensitive
	// ============================================================
	uint32_t video_sta_base = 21*n_iot_group + 2*n_non_iot_group;
	for (uint32_t i = 0; i < n_video; i++) {
		ConfigureApplication (20000 + i, "ns3::UdpSocketFactory",
			wifiStaNodes.Get(video_sta_base + i), csmaNodes.Get(1),
			5, 0, video_mean_rate, video_peak_rate, video_pkt_size,
			csmaInterfaces.GetAddress(1));
	}

	// ============================================================
	// File Download applications (ports 30000-30999)
	// TCP bulk transfer — sustained high rate, loss-sensitive
	// ============================================================
	for (uint32_t i = 0; i < n_file; i++) {
		ConfigureApplication (30000 + i, "ns3::TcpSocketFactory",
			wifiStaNodes.Get(video_sta_base + n_video + i), csmaNodes.Get(0),
			5, 0, file_mean_rate, file_peak_rate, file_pkt_size,
			csmaInterfaces.GetAddress(0));
	}

	// ============================================================
	// Web Browsing applications (ports 40000-40999)
	// ON/OFF HTTP traffic — bursty, balanced QoS needs
	// ============================================================
	for (uint32_t i = 0; i < n_web; i++) {
		ConfigureApplication (40000 + i, "ns3::TcpSocketFactory",
			wifiStaNodes.Get(video_sta_base + n_video + n_file + i), csmaNodes.Get(0),
			5, 0, web_mean_rate, web_peak_rate, web_pkt_size,
			csmaInterfaces.GetAddress(0));
	}

	// ============================================================
	// Non-stationary traffic: additional timed apps on existing nodes
	// Phase 1 (0-20s):  baseline only
	// Phase 2 (20-40s): +video burst (2 extra streams)
	// Phase 3 (30-50s): +IoT surge (extra IoT streams on 5 nodes)
	// Phase 4 (40-60s): +web surge (2 extra web streams)
	// Requires simulationTime >= 60
	// ============================================================
	if (nonstationary) {
		std::cout << "[Non-stationary] Scheduling traffic phase changes" << std::endl;

		// Phase 2: Video burst at t=20-40s (extra streams on existing video nodes)
		for (uint32_t i = 0; i < n_video; i++) {
			ConfigureApplicationTimed (20100 + i, "ns3::UdpSocketFactory",
				wifiStaNodes.Get(video_sta_base + i), csmaNodes.Get(1),
				5, 0, video_mean_rate * 2, video_peak_rate, video_pkt_size,
				csmaInterfaces.GetAddress(1), 20.0, 40.0);
		}

		// Phase 3: IoT surge at t=30-50s (extra streams on 5 existing IoT nodes)
		for (uint32_t i = 0; i < 5 && i < 21*n_iot_group; i++) {
			ConfigureApplicationTimed (10100 + i, "ns3::UdpSocketFactory",
				wifiStaNodes.Get(i), csmaNodes.Get(1),
				1, 0, mean_rate_3, peak_mean_rate_2, avg_pktSize_3,
				csmaInterfaces.GetAddress(1), 30.0, 50.0);
		}

		// Phase 4: Web surge at t=40-60s (extra streams on existing web nodes)
		for (uint32_t i = 0; i < n_web; i++) {
			ConfigureApplicationTimed (40100 + i, "ns3::TcpSocketFactory",
				wifiStaNodes.Get(video_sta_base + n_video + n_file + i), csmaNodes.Get(0),
				5, 0, web_mean_rate * 2, web_peak_rate, web_pkt_size,
				csmaInterfaces.GetAddress(0), 40.0, 60.0);
		}
	}


	// Flow monitor
  FlowMonitorHelper flowmon;
  Ptr<FlowMonitor> monitor = flowmon.InstallAll();

	Simulator::Stop (Seconds (global_stop_time));


	std::cout << "Running the simulation..." << std::endl;
	Simulator::Run();

	monitor->CheckForLostPackets();

	Ptr<Ipv4FlowClassifier> classifier = DynamicCast<Ipv4FlowClassifier> (flowmon.GetClassifier ());
  std::map<FlowId, FlowMonitor::FlowStats> stats = monitor->GetFlowStats ();

	double single_throughput = 0;
	double total_throughput = 0;
	double total_delay_sum = 0;
	double total_rx_packet = 0;
	double total_jitter_sum = 0;

	// Per-class metrics
	double class_throughput[4] = {0, 0, 0, 0};   // video, file, iot, web
	double class_delay_sum[4] = {0, 0, 0, 0};
	double class_rx_packets[4] = {0, 0, 0, 0};
	double class_tx_packets[4] = {0, 0, 0, 0};
	double class_lost_packets[4] = {0, 0, 0, 0};
	double class_jitter_sum[4] = {0, 0, 0, 0};
	const char* class_names[4] = {"Video", "File", "IoT", "Web"};

	std::cout << "Simulation Time: " << global_stop_time << "s / P2P data rate: " << p2p_data_rate << " / P2P delay: " << p2p_delay << " / N of IoT group: " << n_iot_group << " / N of non-IoT group: " << n_non_iot_group <<std::endl;
	std::cout << std::endl << "Number of Stats: " << stats.size() << std::endl;

  for (auto it = stats.begin(); it != stats.end(); ++it) {
		Ipv4FlowClassifier::FiveTuple ft = classifier->FindFlow(it->first);
		FlowMonitor::FlowStats fs = it->second;

		// Classify by destination port
		int cls = -1;
		uint16_t dport = ft.destinationPort;
		if (dport >= 20000 && dport <= 20999) cls = 0;       // Video
		else if (dport >= 30000 && dport <= 30999) cls = 1;   // File
		else if (dport >= 10000 && dport <= 10999) cls = 2;   // IoT
		else if (dport >= 40000 && dport <= 40999) cls = 3;   // Web

    if((fs.timeLastRxPacket.GetSeconds () - fs.timeFirstRxPacket.GetSeconds ()) > 0) {
			single_throughput = fs.rxBytes * 8.0 / (fs.timeLastRxPacket.GetSeconds () - fs.timeFirstRxPacket.GetSeconds ()) / 1000;
			total_throughput += single_throughput;
			if (cls >= 0) class_throughput[cls] += single_throughput;
    }

		total_jitter_sum += fs.jitterSum.GetSeconds();
		total_delay_sum += fs.delaySum.GetSeconds ();
		total_rx_packet += fs.rxPackets;

		if (cls >= 0) {
			class_delay_sum[cls] += fs.delaySum.GetSeconds();
			class_rx_packets[cls] += fs.rxPackets;
			class_tx_packets[cls] += fs.txPackets;
			class_lost_packets[cls] += fs.lostPackets;
			class_jitter_sum[cls] += fs.jitterSum.GetSeconds();
		}
  }

	std::cout << "Total throughput: " << total_throughput << "Kbps" << std::endl;
	std::cout << "Mean delay of all stats: " << total_delay_sum / total_rx_packet << "s" << std::endl;
	std::cout << "Mean jitter of all stats: " << total_jitter_sum / total_rx_packet << "s" << std::endl;

	// Print per-class metrics
	std::cout << std::endl << "=== Per-Class Traffic Metrics ===" << std::endl;
	for (int c = 0; c < 4; c++) {
		std::cout << std::endl << "[" << class_names[c] << "]" << std::endl;
		std::cout << "  Throughput: " << class_throughput[c] << " Kbps" << std::endl;
		if (class_rx_packets[c] > 0) {
			std::cout << "  Mean delay: " << class_delay_sum[c] / class_rx_packets[c] << " s" << std::endl;
			std::cout << "  Mean jitter: " << class_jitter_sum[c] / class_rx_packets[c] << " s" << std::endl;
		}
		double total_pkts = class_tx_packets[c];
		if (total_pkts > 0) {
			std::cout << "  Packet loss rate: " << class_lost_packets[c] / total_pkts * 100.0 << "%" << std::endl;
		}
		std::cout << "  Rx packets: " << class_rx_packets[c] << " / Tx packets: " << class_tx_packets[c] << std::endl;
	}

	// Compute Jain's Fairness Index across classes
	double sum_throughput = 0, sum_sq_throughput = 0;
	int active_classes = 0;
	for (int c = 0; c < 4; c++) {
		if (class_throughput[c] > 0) {
			sum_throughput += class_throughput[c];
			sum_sq_throughput += class_throughput[c] * class_throughput[c];
			active_classes++;
		}
	}
	double fairness = 0;
	if (active_classes > 0 && sum_sq_throughput > 0) {
		fairness = (sum_throughput * sum_throughput) / (active_classes * sum_sq_throughput);
	}
	std::cout << std::endl << "Jain's Fairness Index: " << fairness << std::endl;

	if (training_mode == false) {
		monitor->SerializeToXmlFile("iot-topology-" + queueDiscType + "-testMode-datarate"+ p2p_data_rate + "-delay" + p2p_delay + "-iot" +std::to_string(n_iot_group)+ "-scale" + std::to_string((int)(rewards_weight * 10)) + "-" + std::to_string((int)round(global_stop_time)) + "s-flowMonitor.xml", true, true);
	}
	else {
		monitor->SerializeToXmlFile("iot-topology-" + queueDiscType + "-datarate"+ p2p_data_rate + "-delay" + p2p_delay + "-iot" +std::to_string(n_iot_group)+ "-scale" + std::to_string((int)(rewards_weight * 10)) + "-" + std::to_string((int)round(global_stop_time)) + "s-episode" + std::to_string(episode) + "-flowMonitor.xml", true, true);
	}
	QueueDisc::Stats st = queueDiscs.Get (0)->GetStats ();

	std::cout << std::endl << "<" << queueDiscType << ">" << " Queue Disc Stats from the AP Interface on edge device" << std::endl;

	std::cout << st << std::endl;

	std::cout << "Destroying the simulation..." << std::endl;
	Simulator::Destroy();
	return 0;

}
