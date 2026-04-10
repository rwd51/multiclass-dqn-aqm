/* -*- Mode:C++; c-file-style:"gnu"; indent-tabs-mode:nil; -*- */
/*
 * Copyright (c) 2018 Minsu Kim
 *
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
 * Original Authors: Minsu Kim <minsu1.kim@ryerson.ca>
 *
 * Enhanced with Multi-Class Traffic-Aware DQN-AQM
 * Ported to ns-3.42 API
 */


#pragma clang diagnostic ignored "-Wdelete-non-abstract-non-virtual-dtor"
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include "ns3/log.h"
#include "ns3/enum.h"
#include "ns3/uinteger.h"
#include "ns3/double.h"
#include "ns3/simulator.h"
#include "ns3/abort.h"
#include "ns3/drop-tail-queue.h"
#include "dqn-queue-disc.h"

namespace ns3 {

NS_LOG_COMPONENT_DEFINE ("DqnQueueDisc");

NS_OBJECT_ENSURE_REGISTERED (DqnQueueDisc);

TypeId DqnQueueDisc::GetTypeId()
{
  static TypeId tid = TypeId ("ns3::DqnQueueDisc")
    .SetParent<QueueDisc> ()
    .SetGroupName ("TrafficControl")
    .AddConstructor<DqnQueueDisc> ()
    .AddAttribute ("UpdatePeriod",
                   "Period for selecting an action",
                   TimeValue (Seconds (0.001)),
                   MakeTimeAccessor (&DqnQueueDisc::m_updatePeriod),
                   MakeTimeChecker ())
		.AddAttribute ("MaxSize",
                   "The maximum number of packets accepted by this queue disc",
                   QueueSizeValue (QueueSize ("50p")),
                   MakeQueueSizeAccessor (&QueueDisc::SetMaxSize,
                                          &QueueDisc::GetMaxSize),
                   MakeQueueSizeChecker ())
		.AddAttribute ("DequeueThreshold",
                   "Minimum queue size in byte before dequeue rate is measured",
                   UintegerValue (2000),
                   MakeUintegerAccessor (&DqnQueueDisc::m_dequeueThreshold),
                   MakeUintegerChecker<uint32_t> ())
    .AddAttribute ("DesiredQueueDelay",
                   "Desired queueing delay",
                   TimeValue (Seconds (0.03)),
                   MakeTimeAccessor (&DqnQueueDisc::m_desiredQueueDelay),
                   MakeTimeChecker ())
		.AddAttribute ("PhysicalDataRate",
                   "Physical data rate of the device",
                   DataRateValue (DataRate ("6.5Mbps")),
                   MakeDataRateAccessor (&DqnQueueDisc::m_physicalDataRate),
                   MakeDataRateChecker ())
		.AddAttribute ("BaselineRTT",
                   "Round trip time on p2p link between edge device and cloud gateway",
                   UintegerValue (0),
                   MakeUintegerAccessor (&DqnQueueDisc::m_rtt),
                   MakeUintegerChecker<uint32_t> ())
		.AddAttribute ("IotGroup",
                   "Number of IoT group",
                   UintegerValue (1),
                   MakeUintegerAccessor (&DqnQueueDisc::m_nIotGroup),
                   MakeUintegerChecker<uint32_t> ())
		.AddAttribute ("RewardsWeight",
                   "Weight for trade-off between delay and drop-rate",
                   DoubleValue (0.5),
                   MakeDoubleAccessor (&DqnQueueDisc::m_rewardsWeight),
                   MakeDoubleChecker <double> ())
		.AddAttribute ("Episode",
                   "N th episode",
                   UintegerValue (1),
                   MakeUintegerAccessor (&DqnQueueDisc::m_episode),
                   MakeUintegerChecker<uint32_t> ())
		.AddAttribute ("TrainingMode",
                   "True if it is training mode / False (testing mode)",
                   BooleanValue (true),
                   MakeBooleanAccessor (&DqnQueueDisc::m_trainingMode),
                   MakeBooleanChecker ())
		.AddAttribute ("StatusTrigger",
                   "Show status in std output",
                   BooleanValue (false),
                   MakeBooleanAccessor (&DqnQueueDisc::m_statusTrigger),
                   MakeBooleanChecker ())
  ;

  return tid;
}

DqnQueueDisc::DqnQueueDisc ()
  : QueueDisc (QueueDiscSizePolicy::SINGLE_INTERNAL_QUEUE)
{
  NS_LOG_FUNCTION (this);
	m_eventId = Simulator::Schedule (Seconds (0.0), &DqnQueueDisc::SelectAction, this);
}

DqnQueueDisc::~DqnQueueDisc ()
{
  NS_LOG_FUNCTION (this);
}

void
DqnQueueDisc::DoDispose ()
{
  NS_LOG_FUNCTION (this);

	const char* classNames[NUM_CLASSES] = {"Video", "File", "IoT", "Web"};

	std::cout << std::endl << "Sum of rewards: " << m_rewardsSum << std::endl;
	std::cout << "Episode " << m_episode << " step count: " << m_episodeStepCount << std::endl;
	std::cout << "Number of drop action: " << m_dropCount << ", non-drop action: " << m_nonDropCount << ", random action: " << m_randomCount << std::endl;

	std::cout << "Per-class drop actions:";
	for (uint32_t c = 0; c < NUM_CLASSES; c++) {
		std::cout << " " << classNames[c] << "=" << m_classDropCount[c];
	}
	std::cout << std::endl << std::endl;

	Simulator::Remove (m_eventId);
  QueueDisc::DoDispose ();
}


void
DqnQueueDisc::InitializeParams ()
{
	m_gamma = 0.99;

	m_dequeueRate = 0.0;
	m_dequeueMeasurement = false;
	m_dequeueStart = 0;
	m_dequeueCount = COUNT_INVALID;

	m_actionTrigger = true;
	m_currQueueDelay = Seconds(0);
	m_oldQueueDelay = Seconds(0);
	m_enqueuedPacket = 0;
	m_droppedPacket = 0;
	m_rewardsSum = 0;
	m_done = false;
	m_batchSize = 32;
	m_targetUpdatePeriod = 10;
	m_episodeStepCount = 0;
	m_action = NUM_ACTIONS - 1;  // default: no drop

	m_dropCount = 0;
	m_nonDropCount = 0;
	m_randomCount = 0;

	m_totalClassDrops = 0;
	m_consecutiveSameClass = 0;
	m_lastDropAction = NUM_ACTIONS; // invalid initially
	m_totalArrivals = 0;
	m_enqueuedBytes = 0;
	m_droppedBytes = 0;
	m_totalCumBytesDropped = 0;
	m_totalCumBytesArrived = 0;

	for (uint32_t c = 0; c < NUM_CLASSES; c++) {
		m_classEnqueued[c] = 0;
		m_classDropped[c] = 0;
		m_classInQueue[c] = 0;
		m_classDelay[c] = 0.0;
		m_classArrivalRate[c] = 0.0;
		m_classArrivalCount[c] = 0;
		m_classDropCount[c] = 0;
		m_classTotalDrops[c] = 0;
		m_classTotalArrivals[c] = 0;
		m_classBytesEnqueued[c] = 0;
		m_classBytesDropped[c] = 0;
		m_classCumBytesDropped[c] = 0;
		m_classCumBytesArrived[c] = 0;
	}

	ConstructApproximationFunction();
}


uint32_t DqnQueueDisc::ClassifyPacket(Ptr<QueueDiscItem> item) {
	// Extract destination port from raw packet bytes to avoid
	// circular dependency with the internet module.
	//
	// The QueueDiscItem wraps a packet that has already had its
	// L2 header removed but retains the IPv4 header.
	// IPv4 header layout:
	//   byte 0:  version + IHL
	//   byte 9:  protocol (6=TCP, 17=UDP)
	//   IHL*4 bytes total for header
	// TCP/UDP: destination port is at bytes 2-3 of the L4 header

	Ptr<Packet> pkt = item->GetPacket()->Copy();
	uint32_t pktSize = pkt->GetSize();
	if (pktSize < 24) return 2; // too small, default IoT

	uint8_t buf[44]; // enough for IPv4 header (max 60) + 4 bytes of L4
	uint32_t readLen = std::min(pktSize, (uint32_t)sizeof(buf));
	pkt->CopyData(buf, readLen);

	uint8_t ihl = (buf[0] & 0x0F) * 4;  // IPv4 header length in bytes
	if (ihl < 20 || (ihl + 4) > readLen) return 2; // malformed or too short

	uint8_t protocol = buf[9];
	if (protocol != 6 && protocol != 17) return 2; // not TCP or UDP

	// Destination port is bytes 2-3 of the L4 header (big-endian)
	uint16_t dstPort = (uint16_t)(buf[ihl + 2] << 8) | buf[ihl + 3];

	// Classify by destination port range
	if (dstPort >= 20000 && dstPort <= 20999) return 0;       // Video
	else if (dstPort >= 30000 && dstPort <= 30999) return 1;   // File
	else if (dstPort >= 10000 && dstPort <= 10999) return 2;   // IoT
	else if (dstPort >= 40000 && dstPort <= 40999) return 3;   // Web
	return 2; // default to IoT
}


void DqnQueueDisc::SelectAction() {
	if (m_dequeueRate > 0) {
		if (m_statusTrigger == true) {
			double now = Simulator::Now ().GetSeconds ();
			std::cout << std::endl << "Current virtual time: " << now << std::endl;
			std::cout << "*** Current State ***" << std::endl;
		}
		m_currState.clear();
		m_currState = GetObservation();

		float explore = tiny_dnn::uniform_rand(0.0f, 1.0f);
		if (m_trainingMode == true && explore < 1.0 / (((double)m_episode/5) + 1)) {
			// Random exploration: pick a random action from NUM_ACTIONS
			float r = tiny_dnn::uniform_rand(0.0f, 1.0f);
			m_action = (uint32_t)(r * NUM_ACTIONS);
			if (m_action >= NUM_ACTIONS) m_action = NUM_ACTIONS - 1;

			if (m_statusTrigger == true) {
				if (m_action < NUM_CLASSES) {
					const char* classNames[NUM_CLASSES] = {"Video", "File", "IoT", "Web"};
					std::cout << "Random: drop " << classNames[m_action] << std::endl;
				} else {
					std::cout << "Random: no drop" << std::endl;
				}
			}

			if (m_action < NUM_CLASSES) {
				DropByDQN(m_action);
			}
			m_randomCount++;
		}
		else {
			tiny_dnn::vec_t prediction = m_mainEstimator.predict(m_currState);

			// Action masking: ABSOLUTE 50% cap on byte-weighted drop share
			// No single class can absorb more than 50% of total dropped BYTES
			// This fixes the flaw where relative thresholds (1.3×) allowed IoT
			// (70% of traffic) to absorb 91% of drops
			if (m_totalCumBytesDropped > 1000) {  // need minimum bytes before masking
				for (uint32_t c = 0; c < NUM_CLASSES; c++) {
					double byteDropShare = (double)m_classCumBytesDropped[c] / m_totalCumBytesDropped;
					if (byteDropShare > 0.50) {
						prediction[c] = -1e9; // mask this action
						if (m_statusTrigger) {
							const char* cn[NUM_CLASSES] = {"Video", "File", "IoT", "Web"};
							std::cout << "  MASKED: drop " << cn[c]
							          << " (byteDropShare=" << byteDropShare
							          << " > 0.50)" << std::endl;
						}
					}
				}
			}

			// Find the action with highest Q-value
			m_action = 0;
			for (uint32_t a = 1; a < NUM_ACTIONS; a++) {
				if (prediction[a] > prediction[m_action]) {
					m_action = a;
				}
			}

			if (m_statusTrigger == true) {
				const char* classNames[NUM_CLASSES] = {"Video", "File", "IoT", "Web"};
				if (m_action < NUM_CLASSES) {
					std::cout << "DQN: drop " << classNames[m_action] << std::endl;
				} else {
					std::cout << "DQN: no drop" << std::endl;
				}
				for (uint32_t a = 0; a < NUM_ACTIONS; a++) {
					std::cout << "  Q[" << a << "]=" << prediction[a];
				}
				std::cout << std::endl;
			}

			if (m_action < NUM_CLASSES) {
				m_dropCount++;
				m_classDropCount[m_action]++;
				m_classTotalDrops[m_action]++;
				m_totalClassDrops++;
				// Track consecutive same-class drops
				if (m_action == m_lastDropAction) {
					m_consecutiveSameClass++;
				} else {
					m_consecutiveSameClass = 1;
				}
				m_lastDropAction = m_action;
				DropByDQN(m_action);
			} else {
				m_nonDropCount++;
				m_consecutiveSameClass = 0;
			}
		}

		m_actionTrigger = false;
		m_enqueuedPacket = 0;
		m_droppedPacket = 0;
		m_enqueuedBytes = 0;
		m_droppedBytes = 0;
		for (uint32_t c = 0; c < NUM_CLASSES; c++) {
			m_classArrivalCount[c] = 0;
			m_classEnqueued[c] = 0;
			m_classDropped[c] = 0;
			m_classBytesEnqueued[c] = 0;
			m_classBytesDropped[c] = 0;
		}
		m_oldQueueDelay = m_currQueueDelay;
		m_eventId = Simulator::Schedule (m_updatePeriod, &DqnQueueDisc::CalculateRewards, this);

	}

	if (m_actionTrigger == true) {
		m_eventId = Simulator::Schedule (m_updatePeriod, &DqnQueueDisc::SelectAction, this);
	}
}


void DqnQueueDisc::DropByDQN(uint32_t targetClass) {
	// Scan queue for a packet of the target class and drop it
	uint32_t nPackets = GetInternalQueue(0)->GetNPackets();
	for (uint32_t i = 0; i < nPackets; i++) {
		Ptr<QueueDiscItem> item = GetInternalQueue(0)->Dequeue();
		if (!item) break;

		uint32_t cls = ClassifyPacket(item);
		if (cls == targetClass) {
			uint32_t dBytes = item->GetSize();
			m_classCumBytesDropped[cls] += dBytes;
			m_totalCumBytesDropped += dBytes;
			DropAfterDequeue(item, DQN_PROB_DROP);
			PacketProcessingRate(item, m_dequeueMeasurement, m_dequeueThreshold, m_dequeueStart, m_dequeueCount, m_dequeueRate);
			if (m_classInQueue[cls] > 0) m_classInQueue[cls]--;
			return;
		} else {
			// Re-enqueue packets of other classes (put back)
			GetInternalQueue(0)->Enqueue(item);
		}
	}
	// If no packet of target class found, drop from head as fallback
	if (!GetInternalQueue(0)->IsEmpty()) {
		Ptr<QueueDiscItem> item = GetInternalQueue(0)->Dequeue();
		uint32_t cls = ClassifyPacket(item);
		uint32_t dBytes = item->GetSize();
		m_classCumBytesDropped[cls] += dBytes;
		m_totalCumBytesDropped += dBytes;
		if (m_classInQueue[cls] > 0) m_classInQueue[cls]--;
		DropAfterDequeue(item, DQN_PROB_DROP);
		PacketProcessingRate(item, m_dequeueMeasurement, m_dequeueThreshold, m_dequeueStart, m_dequeueCount, m_dequeueRate);
	}
}

void DqnQueueDisc::CalculateRewards() {
	if (m_statusTrigger == true)
		std::cout << std::endl <<  "*** Next State ***" << std::endl;

	m_nextState.clear();
	m_nextState = GetObservation();

	if (m_currState != m_nextState) {
		if (m_statusTrigger == true)
			std::cout << std::endl << "*** Rewards ***" << std::endl;

		// === v5 Byte-Weighted Multi-Objective Reward Function ===
		// Key change: all drop metrics use BYTES not packet counts.
		// This makes dropping large UDP Video packets (1200B) the cheapest way
		// to free bandwidth, instead of many small IoT packets (94B).
		// TCP retransmission cost is applied as a multiplier on bytes dropped.

		// 1. Delay component: reward low delay across all classes
		double delayReward = 0.0;
		double desiredDelay = m_desiredQueueDelay.GetSeconds();
		for (uint32_t c = 0; c < NUM_CLASSES; c++) {
			double classWeight[NUM_CLASSES] = {0.35, 0.10, 0.25, 0.30};
			double classDelay = m_classDelay[c];
			delayReward += classWeight[c] * (desiredDelay - classDelay);
		}

		// 2. Loss component: BYTE-WEIGHTED loss with TCP retransmission cost
		//    Dropping 1 TCP packet wastes 2× bytes (original + retransmit)
		//    Dropping 1 UDP packet wastes 1× bytes (no retransmit)
		double lossReward = 0.0;
		double tcpCost[NUM_CLASSES] = {1.0, 3.0, 1.5, 1.5}; // Video=UDP, File=TCP(3x: retransmit+cwnd halving), IoT=mix, Web=TCP
		double lossWeight[NUM_CLASSES] = {0.15, 0.30, 0.30, 0.25};
		for (uint32_t c = 0; c < NUM_CLASSES; c++) {
			uint64_t totalBytes = m_classBytesEnqueued[c] + m_classBytesDropped[c];
			double byteLossRate = (totalBytes > 0) ? (double)m_classBytesDropped[c] / totalBytes : 0.0;
			// Effective bandwidth cost = bytes dropped × TCP retransmit multiplier
			lossReward -= lossWeight[c] * byteLossRate * tcpCost[c];
		}

		// 3. Throughput component: BYTE-WEIGHTED enqueue ratio
		double throughputReward = 0.0;
		uint64_t totalBytesArrived = m_enqueuedBytes + m_droppedBytes;
		if (totalBytesArrived > 0) {
			throughputReward = (double)m_enqueuedBytes / totalBytesArrived;
		}

		// 4. Fairness component: Jain's fairness index across class throughputs
		double fairnessReward = 0.0;
		double sumRate = 0, sumSqRate = 0;
		uint32_t activeClasses = 0;
		for (uint32_t c = 0; c < NUM_CLASSES; c++) {
			double rate = m_classArrivalRate[c];
			if (rate > 0) {
				sumRate += rate;
				sumSqRate += rate * rate;
				activeClasses++;
			}
		}
		if (activeClasses > 0 && sumSqRate > 0) {
			fairnessReward = (sumRate * sumRate) / (activeClasses * sumSqRate);
		}

		// 5. BYTE-WEIGHTED diversity: penalize class absorbing disproportionate BYTE drops
		//    Fair share based on byte-traffic-share, not packet-count-share
		double actionDiversityReward = 0.0;
		if (m_action < NUM_CLASSES && m_totalCumBytesDropped > 500) {
			double byteDropShare = (double)m_classCumBytesDropped[m_action] / m_totalCumBytesDropped;

			// Fair share = this class's share of total byte arrivals
			double byteFairShare = 0.25;  // fallback
			if (m_totalCumBytesArrived > 0) {
				byteFairShare = (double)m_classCumBytesArrived[m_action] / m_totalCumBytesArrived;
				byteFairShare = std::max(byteFairShare, 0.05);
			}

			if (byteDropShare > byteFairShare) {
				actionDiversityReward = -1.0 * (byteDropShare - byteFairShare) / (1.0 - byteFairShare + 0.01);
			} else {
				actionDiversityReward = 0.5 * (byteFairShare - byteDropShare) / (byteFairShare + 0.01);
			}
		}

		// 6. Bandwidth efficiency bonus: reward dropping classes that free
		//    the most bandwidth per drop with least retransmission cost
		//    Video(UDP,1200B)=best, IoT(TCP/UDP,94B)=worst
		double efficiencyReward = 0.0;
		if (m_action < NUM_CLASSES && m_droppedBytes > 0) {
			// Average bytes per dropped packet for the chosen class
			double avgDroppedBytes = (m_classDropped[m_action] > 0) ?
				(double)m_classBytesDropped[m_action] / m_classDropped[m_action] : 0.0;
			// Effective bytes freed = avgDroppedBytes / tcpCost (retransmit wastes some)
			double effectiveFreeBytes = avgDroppedBytes / tcpCost[m_action];
			// Normalize: 1200B UDP packet is the ideal (effectiveFreeBytes/1200)
			efficiencyReward = std::min(1.0, effectiveFreeBytes / 1200.0);
		}

		// 7. Congestion penalty: punish not-dropping when queue is heavily loaded
		double congestionPenalty = 0.0;
		double queueOccupancy = (double)GetCurrentSize().GetValue() / (double)GetMaxSize().GetValue();
		if (m_action == NUM_CLASSES) {  // action 4 = no-drop
			if (queueOccupancy > 0.7) {
				congestionPenalty = -0.5 * (queueOccupancy - 0.7) / 0.3;
			}
		} else {
			if (queueOccupancy > 0.5) {
				congestionPenalty = 0.2 * (queueOccupancy - 0.5) / 0.5;
			}
		}

		// Combine: delay=0.20, byteLoss=0.15, byteThroughput=0.10, fairness=0.10,
		//          byteDiversity=0.20, efficiency=0.10, congestion=0.15
		m_singleReward = 0.20 * delayReward
		               + 0.15 * lossReward
		               + 0.10 * throughputReward
		               + 0.10 * fairnessReward
		               + 0.20 * actionDiversityReward
		               + 0.10 * efficiencyReward
		               + 0.15 * congestionPenalty;

		// Penalty: dropping from empty queue is bad
		if (m_action < NUM_CLASSES && m_classInQueue[m_action] == 0 && GetCurrentSize().GetValue() == 0) {
			m_singleReward = -1.0;
		}

		m_singleReward = std::max(-1.0, m_singleReward);
		m_singleReward = std::min(1.0, m_singleReward);

		if (m_statusTrigger == true) {
			std::cout << "delay reward: " << delayReward << std::endl;
			std::cout << "byte-loss reward: " << lossReward << std::endl;
			std::cout << "byte-throughput reward: " << throughputReward << std::endl;
			std::cout << "fairness reward: " << fairnessReward << std::endl;
			std::cout << "byte-diversity reward: " << actionDiversityReward << std::endl;
			std::cout << "efficiency reward: " << efficiencyReward << std::endl;
			std::cout << "combined reward: " << m_singleReward << std::endl << std::endl;
		}

		m_rewardsSum += m_singleReward;

		m_episodeStepCount++;

		if (m_trainingMode == true) {
			experience_t experience{m_currState, m_action, m_singleReward, m_nextState, m_done};
			m_replayMemory.push_back(experience);
			// Cap replay memory to prevent shuffle slowdown at long simulations
			while (m_replayMemory.size() > 10000) {
				m_replayMemory.pop_front();
			}

			if (m_replayMemory.size() < m_batchSize && m_done == true) {
				{ static std::mt19937 g(std::random_device{}()); std::shuffle(m_replayMemory.begin(), m_replayMemory.end(), g); }
				m_batchSize = m_replayMemory.size();
				UpdateModel(m_replayMemory);
			}

			if (m_replayMemory.size() >= m_batchSize) {
				memory_t minibatch;

				{ static std::mt19937 g(std::random_device{}()); std::shuffle(m_replayMemory.begin(), m_replayMemory.end(), g); }
				for (uint32_t i = 0; i < m_batchSize; i++) {
					minibatch.push_back(m_replayMemory[i]);
				}

				UpdateModel(minibatch);
			}
		}


		if ( (m_currQueueDelay.GetSeconds () < 0.5 * m_desiredQueueDelay.GetSeconds ()) && (m_oldQueueDelay.GetSeconds () < (0.5 * m_desiredQueueDelay.GetSeconds ())) && (m_action == NUM_ACTIONS - 1) && (m_dequeueRate > 0)) {
			m_dequeueCount = COUNT_INVALID;
			m_dequeueRate = 0.0;
		}
	}

	else
		if (m_statusTrigger == true)
			std::cout << std::endl<< "Next state is same as current state.." << std::endl;

	m_action = NUM_ACTIONS - 1;  // default: no drop
	m_actionTrigger = true;

	m_eventId = Simulator::Schedule (NanoSeconds(0), &DqnQueueDisc::SelectAction, this);
}


void DqnQueueDisc::UpdateModel(memory_t m) {
	std::vector<observation_t> currStates;
	int done;
	std::vector<tiny_dnn::vec_t> targets;

	for(uint32_t i = 0; i < m.size(); i++) {
		currStates.push_back(std::get<0>(m[i]));

		if (std::get<4>(m[i]) == true)
			done = 0;
		else
			done = 1;

		// Double DQN: main network selects best action, target network evaluates it
		// This reduces Q-value overestimation that drives degenerate single-class dropping
		tiny_dnn::vec_t mainPred = m_mainEstimator.predict(std::get<3>(m[i]));
		uint32_t bestAction = 0;
		for (uint32_t a = 1; a < NUM_ACTIONS; a++) {
			if (mainPred[a] > mainPred[bestAction]) bestAction = a;
		}
		tiny_dnn::vec_t targetPred = m_targetEstimator.predict(std::get<3>(m[i]));
		double selectedQ = targetPred[bestAction];

		double q_target = std::get<2>(m[i]) + (m_gamma * selectedQ * done);

		tiny_dnn::vec_t prediction = m_mainEstimator.predict(currStates[i]);
		prediction[std::get<1>(m[i])] = q_target;
		targets.push_back(prediction);
	}

	tiny_dnn::adam optimizer;
	optimizer.alpha = 0.01;

	if (m_statusTrigger == true)
		std::cout << "Training..." << std::endl;

	m_mainEstimator.fit<tiny_dnn::mse>(optimizer, currStates, targets, m_batchSize, 1);

	m_mainEstimator.save("dqnMCMainEstimator" + std::to_string(m_nIotGroup) + std::to_string((int)(m_rewardsWeight * 10)) + std::to_string(m_rtt));
	m_targetEstimator.save("dqnMCTargetEstimator" + std::to_string(m_nIotGroup) + std::to_string((int)(m_rewardsWeight * 10)) + std::to_string(m_rtt));

	if (m_episodeStepCount % m_targetUpdatePeriod == 0)
		m_targetEstimator.load("dqnMCMainEstimator" + std::to_string(m_nIotGroup) + std::to_string((int)(m_rewardsWeight * 10)) + std::to_string(m_rtt));

	if (m_done == true) {
	m_targetEstimator.load("dqnMCMainEstimator" + std::to_string(m_nIotGroup) + std::to_string((int)(m_rewardsWeight * 10)) + std::to_string(m_rtt));
		exit(1);
	}
}


void DqnQueueDisc::ConstructApproximationFunction() {
	if (m_episode == 1 && m_trainingMode == true) {
		using fc_relu = tiny_dnn::layers::fc<tiny_dnn::activation::relu>;
		using fc_softmax = tiny_dnn::layers::fc<tiny_dnn::activation::softmax>;

		// Expanded network: STATE_SIZE(18) -> 128 -> 128 -> NUM_ACTIONS(5)
		m_mainEstimator << fc_relu(STATE_SIZE, 128)
			 << fc_relu(128, 128)
			 << fc_softmax(128, NUM_ACTIONS);

		m_targetEstimator << fc_relu(STATE_SIZE, 128)
			 << fc_relu(128, 128)
			 << fc_softmax(128, NUM_ACTIONS);

		m_mainEstimator.weight_init(tiny_dnn::weight_init::xavier());
		m_targetEstimator.weight_init(tiny_dnn::weight_init::xavier());
	}

	else {
		m_mainEstimator.load("dqnMCMainEstimator" + std::to_string(m_nIotGroup) + std::to_string((int)(m_rewardsWeight * 10)) + std::to_string(m_rtt));
		m_targetEstimator.load("dqnMCTargetEstimator" + std::to_string(m_nIotGroup) + std::to_string((int)(m_rewardsWeight * 10)) + std::to_string(m_rtt));
	}
}

observation_t DqnQueueDisc::GetObservation() {
	observation_t ob;

	if (m_dequeueRate > 0) {
		m_currQueueDelay = Time (Seconds (GetInternalQueue (0)->GetNBytes () / m_dequeueRate));
	}
	else {
		m_currQueueDelay = Time (Seconds(0));
	}

	// 1. Overall queue occupancy (normalized by max size)
	double maxPkts = (double)GetMaxSize().GetValue();
	ob.push_back(GetCurrentSize().GetValue() / maxPkts);

	// 2-5. Per-class estimated delay (normalized by desired delay for bandwidth independence)
	double refDelay = m_desiredQueueDelay.GetSeconds();
	if (refDelay <= 0) refDelay = 0.03; // fallback 30ms
	for (uint32_t c = 0; c < NUM_CLASSES; c++) {
		ob.push_back(m_classDelay[c] / refDelay);
	}

	// 6-9. Per-class arrival rate (normalized)
	double totalArrival = 0;
	for (uint32_t c = 0; c < NUM_CLASSES; c++) totalArrival += m_classArrivalRate[c];
	for (uint32_t c = 0; c < NUM_CLASSES; c++) {
		ob.push_back(totalArrival > 0 ? m_classArrivalRate[c] / totalArrival : 0.0);
	}

	// 10-13. Per-class loss rate
	for (uint32_t c = 0; c < NUM_CLASSES; c++) {
		double total = m_classEnqueued[c] + m_classDropped[c];
		ob.push_back(total > 0 ? (double)m_classDropped[c] / total : 0.0);
	}

	// 14-17. Per-class queue share (fraction of queue occupied by each class)
	uint32_t totalInQueue = 0;
	for (uint32_t c = 0; c < NUM_CLASSES; c++) totalInQueue += m_classInQueue[c];
	for (uint32_t c = 0; c < NUM_CLASSES; c++) {
		ob.push_back(totalInQueue > 0 ? (double)m_classInQueue[c] / totalInQueue : 0.0);
	}

	// 18. Drop concentration (max fraction of drops going to any single class)
	double dropConcentration = 0.0;
	if (m_totalClassDrops > 0) {
		for (uint32_t c = 0; c < NUM_CLASSES; c++) {
			double frac = (double)m_classTotalDrops[c] / m_totalClassDrops;
			if (frac > dropConcentration) dropConcentration = frac;
		}
	}
	ob.push_back(dropConcentration);

	if (m_statusTrigger == true) {
		const char* classNames[NUM_CLASSES] = {"Video", "File", "IoT", "Web"};
		std::cout << "Queue occupancy: " << GetCurrentSize().GetValue() << "/" << GetMaxSize().GetValue() << std::endl;
		for (uint32_t c = 0; c < NUM_CLASSES; c++) {
			std::cout << classNames[c] << " - delay:" << m_classDelay[c]
			          << "s arrRate:" << m_classArrivalRate[c]
			          << " inQueue:" << m_classInQueue[c]
			          << " qShare:" << (totalInQueue > 0 ? (double)m_classInQueue[c]/totalInQueue : 0.0) << std::endl;
		}
		std::cout << "Drop concentration: " << dropConcentration << std::endl;
	}

	return ob;
}


void DqnQueueDisc::PacketProcessingRate(Ptr<QueueDiscItem>& item, bool& measurement, uint32_t& threshold, double& start, uint64_t& count, double& rate) {
	double now = Simulator::Now ().GetSeconds ();
	uint32_t pktSize = item->GetSize();

	if ((GetInternalQueue (0)->GetNBytes () >= threshold) && (!measurement)) {
		start = now;
		count = 0;
		measurement = true;
	}
	if (measurement) {
		count += pktSize;

		if (count >= threshold) {
			double tmp = now - start;

			if (tmp > 0) {
				if (rate == 0) {
					rate = (double)count / tmp;
				}
				else {
					rate = (0.5 * rate) + (0.5 * (count / tmp));
				}
			}
			if (GetInternalQueue (0)->GetNBytes () > threshold) {
				start = now;
				count = 0;
				measurement = true;
			}
			else {
				count = 0;
				measurement = false;
			}
		}
	}
}

bool
DqnQueueDisc::DoEnqueue (Ptr<QueueDiscItem> item)
{
  NS_LOG_FUNCTION (this << item);

	QueueSize nQueued = GetCurrentSize ();
	uint32_t cls = ClassifyPacket(item);

	m_classArrivalCount[cls]++;
	m_classTotalArrivals[cls]++;
	m_totalArrivals++;
	uint32_t pktBytes = item->GetSize();
	m_classCumBytesArrived[cls] += pktBytes;
	m_totalCumBytesArrived += pktBytes;
	// Exponential moving average for arrival rate
	m_classArrivalRate[cls] = 0.8 * m_classArrivalRate[cls] + 0.2 * m_classArrivalCount[cls];

  if (nQueued + item > GetMaxSize ())
    {
			m_droppedPacket++;
			m_droppedBytes += pktBytes;
			m_classDropped[cls]++;
			m_classBytesDropped[cls] += pktBytes;
			m_classCumBytesDropped[cls] += pktBytes;
			m_totalCumBytesDropped += pktBytes;
      DropBeforeEnqueue (item, EXCEEDED_DROP);
      return false;
    }

	m_enqueuedPacket++;
	m_enqueuedBytes += pktBytes;
	m_classEnqueued[cls]++;
	m_classBytesEnqueued[cls] += pktBytes;
	m_classInQueue[cls]++;

	// Update per-class delay estimate
	if (m_dequeueRate > 0) {
		m_classDelay[cls] = (double)m_classInQueue[cls] * item->GetSize() / m_dequeueRate;
	}

	bool retval = GetInternalQueue (0)->Enqueue (item);

  NS_LOG_LOGIC ("\t bytesInQueue  " << GetInternalQueue (0)->GetNBytes ());
  NS_LOG_LOGIC ("\t packetsInQueue  " << GetInternalQueue (0)->GetNPackets ());

  return retval;
}

Ptr<QueueDiscItem>
DqnQueueDisc::DoDequeue ()
{
  NS_LOG_FUNCTION (this);


	if (GetInternalQueue (0)->IsEmpty ())
    {
      NS_LOG_LOGIC ("Queue empty");
      return nullptr;
    }

  Ptr<QueueDiscItem> item = GetInternalQueue (0)->Dequeue ();

	uint32_t cls = ClassifyPacket(item);
	if (m_classInQueue[cls] > 0) m_classInQueue[cls]--;

	PacketProcessingRate(item, m_dequeueMeasurement, m_dequeueThreshold, m_dequeueStart, m_dequeueCount, m_dequeueRate);

	return item;
}


bool
DqnQueueDisc::CheckConfig ()
{
  NS_LOG_FUNCTION (this);
  if (GetNQueueDiscClasses () > 0)
    {
      NS_LOG_ERROR ("DqnQueueDisc cannot have classes");
      return false;
    }

  if (GetNPacketFilters () > 0)
    {
      NS_LOG_ERROR ("DqnQueueDisc cannot have packet filters");
      return false;
    }

  if (GetNInternalQueues () == 0)
    {
      AddInternalQueue (CreateObjectWithAttributes<DropTailQueue<QueueDiscItem> >
                          ("MaxSize", QueueSizeValue (GetMaxSize ())));
    }

  if (GetNInternalQueues () != 1)
    {
      NS_LOG_ERROR ("DqnQueueDisc needs 1 internal queue");
      return false;
    }

  return true;
}

} //namespace ns3
