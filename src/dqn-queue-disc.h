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


#ifndef DQN_QUEUE_DISC_H
#define DQN_QUEUE_DISC_H

#include "ns3/queue-disc.h"
#include "ns3/nstime.h"
#include "ns3/boolean.h"
#include "ns3/data-rate.h"
#include "ns3/timer.h"
#include "ns3/event-id.h"

#include "tiny_dnn/tiny_dnn.h"

#include <vector>
#include <tuple>
#include <deque>
#include <algorithm>
#include <cmath>
#include <random>

// Number of traffic classes: Video(0), File(1), IoT(2), Web(3)
static const uint32_t NUM_CLASSES = 4;

// Actions: 0=drop Video, 1=drop File, 2=drop IoT, 3=drop Web, 4=no drop
static const uint32_t NUM_ACTIONS = 5;

// State size: queue_occupancy(1) + per-class[delay(4) + arrival_rate(4) + loss_rate(4) + queue_share(4)] + drop_concentration(1) = 18
static const uint32_t STATE_SIZE = 1 + 4 * NUM_CLASSES + 1;

using action_t = uint32_t;
using observation_t = tiny_dnn::vec_t;
using experience_t = std::tuple<observation_t, action_t, double, observation_t, bool>;
using memory_t = std::deque<experience_t>;

namespace ns3 {

class TraceContainer;

/**
 * \ingroup traffic-control
 *
 * \brief Implements Multi-Class Traffic-Aware DQN Active Queue Management
 *
 * The agent observes per-class queue metrics and decides which class
 * to drop from (or not drop) to optimize delay, loss, throughput,
 * and fairness simultaneously.
 */
class DqnQueueDisc : public QueueDisc
{
public:
  static TypeId GetTypeId();

  DqnQueueDisc();
  ~DqnQueueDisc() override;

protected:
  void DoDispose() override;

private:
  bool DoEnqueue(Ptr<QueueDiscItem> item) override;
  Ptr<QueueDiscItem> DoDequeue() override;
  bool CheckConfig() override;
  void InitializeParams() override;

	void ConstructApproximationFunction();
	observation_t GetObservation();
	void PacketProcessingRate(Ptr<QueueDiscItem>& item, bool& measurement, uint32_t& threshold, double& start, uint64_t& count, double& rate);
	void SelectAction();
	void DropByDQN(uint32_t targetClass);
	void CalculateRewards();
	void UpdateModel(memory_t m);

	// Classify packet to traffic class by destination port
	uint32_t ClassifyPacket(Ptr<QueueDiscItem> item);

	static constexpr const char* EXCEEDED_DROP = "Dropped by exceeded queue";
	static constexpr const char* DQN_PROB_DROP = "Dropped by DQN prediction";
	static const uint64_t COUNT_INVALID = std::numeric_limits<uint64_t>::max();

	// ** Variables for dequeue rate
	double m_dequeueRate;
	double m_dequeueStart;
  uint64_t m_dequeueCount;
  bool m_dequeueMeasurement;
  uint32_t m_dequeueThreshold;

	Time m_currQueueDelay;
	Time m_oldQueueDelay;
	Time m_desiredQueueDelay;

	tiny_dnn::network<tiny_dnn::sequential> m_mainEstimator;
	tiny_dnn::network<tiny_dnn::sequential> m_targetEstimator;

	// ** Per-class tracking
	uint32_t m_classEnqueued[NUM_CLASSES];
	uint32_t m_classDropped[NUM_CLASSES];
	uint32_t m_classInQueue[NUM_CLASSES];         // current packets in queue per class
	double m_classDelay[NUM_CLASSES];             // estimated delay per class
	double m_classArrivalRate[NUM_CLASSES];        // arrival rate per class (packets/step)
	uint32_t m_classArrivalCount[NUM_CLASSES];    // arrivals in current step

	// ** Variables for reward function
	double m_rewardsWeight;
	DataRate m_physicalDataRate;
	uint32_t m_nIotGroup;
	double m_singleReward;
	uint32_t m_enqueuedPacket;
	uint32_t m_droppedPacket;
	double m_gamma;
	double m_rewardsSum;

	observation_t m_currState;
	observation_t m_nextState;

	action_t m_action;

	memory_t m_replayMemory;

	bool m_done;

	uint32_t m_batchSize;
	uint32_t m_targetUpdatePeriod;

	Time m_updatePeriod;
	EventId m_eventId;
	bool m_actionTrigger;

	uint32_t m_episode;
	uint32_t m_episodeStepCount;

	bool m_trainingMode;

	uint32_t m_dropCount;
	uint32_t m_nonDropCount;
	uint32_t m_randomCount;
	uint32_t m_classDropCount[NUM_CLASSES];  // per-class drop action counts
	uint32_t m_totalClassDrops;             // total DQN drops across all classes (running)
	uint32_t m_consecutiveSameClass;        // consecutive drops on same class
	action_t m_lastDropAction;              // last drop action taken
	uint32_t m_classTotalDrops[NUM_CLASSES]; // cumulative per-class drops (entire episode)
	uint32_t m_classTotalArrivals[NUM_CLASSES]; // cumulative per-class arrivals (entire episode)
	uint32_t m_totalArrivals;                   // total arrivals across all classes

	// ** Byte-weighted tracking (per-step, reset each action)
	uint64_t m_classBytesEnqueued[NUM_CLASSES];
	uint64_t m_classBytesDropped[NUM_CLASSES];
	uint64_t m_enqueuedBytes;
	uint64_t m_droppedBytes;

	// ** Byte-weighted tracking (cumulative, entire episode)
	uint64_t m_classCumBytesDropped[NUM_CLASSES];
	uint64_t m_totalCumBytesDropped;
	uint64_t m_classCumBytesArrived[NUM_CLASSES];
	uint64_t m_totalCumBytesArrived;

	bool m_statusTrigger;
	uint32_t m_rtt;
};

};   // namespace ns3

#endif
