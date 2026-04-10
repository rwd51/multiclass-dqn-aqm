#!/bin/bash
# v5 Byte-Weighted DQN: 10-seed comparison at 3Mbps (30s each)
# Uses trained v5 model (byte-weighted reward + absolute 50% masking)
cd "$HOME/Desktop/ns-3.42"

SEEDS=(1 2 3 4 5 6 7 8 9 10)
AQMS=("DQN" "PfifoFast" "CoDel" "RED" "PIE")
CSV="$HOME/Desktop/ns3 project/DQN-based-AQM/v5_comparison_results.csv"

echo "seed,queue_disc,total_throughput_kbps,mean_delay_s,mean_jitter_s,video_tp,video_delay,video_loss,file_tp,file_delay,file_loss,iot_tp,iot_delay,iot_loss,web_tp,web_delay,web_loss,fairness" > "$CSV"

for seed in "${SEEDS[@]}"; do
  echo ""
  echo "========================================"
  echo "  Seed $seed / ${#SEEDS[@]}"
  echo "========================================"

  for aqm in "${AQMS[@]}"; do
    echo "  Running $aqm (seed=$seed)..."
    if [ "$aqm" = "DQN" ]; then
      out=$(./ns3 run "iot_topology --queueDiscType=$aqm --data_rate=3Mbps --training_mode=false --simulationTime=30 --delay=10ms --RngRun=$seed" 2>&1)
    else
      out=$(./ns3 run "iot_topology --queueDiscType=$aqm --data_rate=3Mbps --simulationTime=30 --delay=10ms --RngRun=$seed" 2>&1)
    fi

    tp=$(echo "$out" | grep "Total throughput:" | awk '{print $3}' | sed 's/Kbps//')
    delay=$(echo "$out" | grep "Mean delay of all" | awk '{print $6}' | sed 's/s//')
    jitter=$(echo "$out" | grep "Mean jitter of all" | awk '{print $6}' | sed 's/s//')

    v_tp=$(echo "$out" | sed -n '/\[Video\]/,/\[File\]/p' | grep "Throughput:" | awk '{print $2}')
    v_d=$(echo "$out" | sed -n '/\[Video\]/,/\[File\]/p' | grep "Mean delay:" | awk '{print $3}' | sed 's/s//')
    v_l=$(echo "$out" | sed -n '/\[Video\]/,/\[File\]/p' | grep "Packet loss rate:" | awk '{print $4}' | sed 's/%//')

    f_tp=$(echo "$out" | sed -n '/\[File\]/,/\[IoT\]/p' | grep "Throughput:" | awk '{print $2}')
    f_d=$(echo "$out" | sed -n '/\[File\]/,/\[IoT\]/p' | grep "Mean delay:" | awk '{print $3}' | sed 's/s//')
    f_l=$(echo "$out" | sed -n '/\[File\]/,/\[IoT\]/p' | grep "Packet loss rate:" | awk '{print $4}' | sed 's/%//')

    i_tp=$(echo "$out" | sed -n '/\[IoT\]/,/\[Web\]/p' | grep "Throughput:" | awk '{print $2}')
    i_d=$(echo "$out" | sed -n '/\[IoT\]/,/\[Web\]/p' | grep "Mean delay:" | awk '{print $3}' | sed 's/s//')
    i_l=$(echo "$out" | sed -n '/\[IoT\]/,/\[Web\]/p' | grep "Packet loss rate:" | awk '{print $4}' | sed 's/%//')

    w_tp=$(echo "$out" | sed -n '/\[Web\]/,/Jain/p' | grep "Throughput:" | awk '{print $2}')
    w_d=$(echo "$out" | sed -n '/\[Web\]/,/Jain/p' | grep "Mean delay:" | awk '{print $3}' | sed 's/s//')
    w_l=$(echo "$out" | sed -n '/\[Web\]/,/Jain/p' | grep "Packet loss rate:" | awk '{print $4}' | sed 's/%//')

    fair=$(echo "$out" | grep "Jain's Fairness" | awk '{print $NF}')

    echo "$seed,$aqm,$tp,$delay,$jitter,$v_tp,$v_d,$v_l,$f_tp,$f_d,$f_l,$i_tp,$i_d,$i_l,$w_tp,$w_d,$w_l,$fair" >> "$CSV"
    echo "    $tp Kbps | ${delay}s delay | fairness=$fair"
  done
done

echo ""
echo "v5 comparison results saved to: $CSV"
echo "Done!"
