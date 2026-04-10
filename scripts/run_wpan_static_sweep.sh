#!/bin/bash
# Parameter sweep: WPAN 802.15.4 Static topology
# Varies: nNodes, nFlows, pktPerSec, txRangeMultiplier (coverage area)
# AQMs: DQN (test mode), PfifoFast, CoDel, RED, PIE
# Results saved to: results_assignment/wpan_static_*.csv

cd "$HOME/Desktop/ns-3.42"
OUTDIR="$HOME/Desktop/ns3 project/DQN-based-AQM/results_assignment"
mkdir -p "$OUTDIR"

AQMS=("DQN" "PfifoFast" "CoDel" "RED" "PIE")
SEEDS=(1 2 3)
SIM_TIME=30

run_sim() {
    local aqm=$1; shift
    local extra_args="$@"
    if [ "$aqm" = "DQN" ]; then
        ./ns3 run "wpan_static_topology --queueDiscType=$aqm --trainingMode=false --simTime=$SIM_TIME $extra_args" 2>&1
    else
        ./ns3 run "wpan_static_topology --queueDiscType=$aqm --simTime=$SIM_TIME $extra_args" 2>&1
    fi
}

parse_and_write() {
    local out="$1"
    local csv="$2"
    local sweep_param="$3"
    local sweep_val="$4"
    local aqm="$5"
    local seed="$6"

    tp=$(echo "$out"      | grep "Total throughput:"        | awk '{print $3}' | sed 's/Kbps//')
    delay=$(echo "$out"   | grep "Mean delay of all stats:" | awk '{print $6}' | sed 's/s//')
    jitter=$(echo "$out"  | grep "Mean jitter of all stats:"| awk '{print $6}' | sed 's/s//')
    pdr=$(echo "$out"     | grep "Packet Delivery Ratio:"   | awk '{print $4}')
    pdrLoss=$(echo "$out" | grep "Packet Drop Ratio:"       | awk '{print $4}')
    energy=$(echo "$out"  | grep "Total energy consumed:"   | awk '{print $4}' | sed 's/J//')
    meanEnergy=$(echo "$out" | grep "Mean energy per node:" | awk '{print $5}' | sed 's/J//')

    echo "$sweep_param,$sweep_val,$aqm,$seed,$tp,$delay,$jitter,$pdr,$pdrLoss,$energy,$meanEnergy" >> "$csv"
    echo "  [$aqm seed=$seed] tp=$tp delay=$delay pdr=$pdr energy=${energy}J"
}

# ============================================================
# 1. Vary nNodes (20,40,60,80,100) — nFlows scales with nNodes (nNodes/4)
# fixed: pps=30, txMult=1
# ============================================================
CSV="$OUTDIR/wpan_static_vary_nodes.csv"
echo "sweep_param,sweep_val,aqm,seed,throughput_kbps,mean_delay_s,mean_jitter_s,pdr,pdr_loss,total_energy_j,mean_energy_per_node_j" > "$CSV"
echo "=== WPAN Static: Varying nNodes ==="
for nNodes in 20 40 60 80 100; do
    nFlows=$((nNodes / 4))
    echo "  nNodes=$nNodes nFlows=$nFlows"
    for aqm in "${AQMS[@]}"; do
        for seed in "${SEEDS[@]}"; do
            out=$(run_sim "$aqm" "--nNodes=$nNodes --nFlows=$nFlows --pktPerSec=30 --txRangeMultiplier=1 --RngRun=$seed")
            parse_and_write "$out" "$CSV" "nNodes" "$nNodes" "$aqm" "$seed"
        done
    done
done
echo "Saved: $CSV"

# ============================================================
# 2. Vary nFlows (10,20,30,40,50) — fixed: nodes=40, pps=200, txMult=1
# ============================================================
CSV="$OUTDIR/wpan_static_vary_flows.csv"
echo "sweep_param,sweep_val,aqm,seed,throughput_kbps,mean_delay_s,mean_jitter_s,pdr,pdr_loss,total_energy_j,mean_energy_per_node_j" > "$CSV"
echo "=== WPAN Static: Varying nFlows ==="
for nFlows in 10 20 30 40 50; do
    echo "  nFlows=$nFlows"
    for aqm in "${AQMS[@]}"; do
        for seed in "${SEEDS[@]}"; do
            out=$(run_sim "$aqm" "--nNodes=40 --nFlows=$nFlows --pktPerSec=30 --txRangeMultiplier=1 --RngRun=$seed")
            parse_and_write "$out" "$CSV" "nFlows" "$nFlows" "$aqm" "$seed"
        done
    done
done
echo "Saved: $CSV"

# ============================================================
# 3. Vary pktPerSec (100,200,300,400,500) — fixed: nodes=40, flows=20, txMult=1
# ============================================================
CSV="$OUTDIR/wpan_static_vary_pps.csv"
echo "sweep_param,sweep_val,aqm,seed,throughput_kbps,mean_delay_s,mean_jitter_s,pdr,pdr_loss,total_energy_j,mean_energy_per_node_j" > "$CSV"
echo "=== WPAN Static: Varying pktPerSec ==="
for pps in 10 20 30 40 50; do
    echo "  pktPerSec=$pps"
    for aqm in "${AQMS[@]}"; do
        for seed in "${SEEDS[@]}"; do
            out=$(run_sim "$aqm" "--nNodes=40 --nFlows=20 --pktPerSec=$pps --txRangeMultiplier=1 --RngRun=$seed")
            parse_and_write "$out" "$CSV" "pktPerSec" "$pps" "$aqm" "$seed"
        done
    done
done
echo "Saved: $CSV"

# ============================================================
# 4. Vary txRangeMultiplier (1,2,3,4,5) = coverage area
# fixed: nodes=40, flows=20, pps=200
# ============================================================
CSV="$OUTDIR/wpan_static_vary_coverage.csv"
echo "sweep_param,sweep_val,aqm,seed,throughput_kbps,mean_delay_s,mean_jitter_s,pdr,pdr_loss,total_energy_j,mean_energy_per_node_j" > "$CSV"
echo "=== WPAN Static: Varying coverage area ==="
for txMult in 1 2 3 4 5; do
    echo "  txRangeMultiplier=$txMult"
    for aqm in "${AQMS[@]}"; do
        for seed in "${SEEDS[@]}"; do
            out=$(run_sim "$aqm" "--nNodes=40 --nFlows=20 --pktPerSec=30 --txRangeMultiplier=$txMult --RngRun=$seed")
            parse_and_write "$out" "$CSV" "txRangeMult" "$txMult" "$aqm" "$seed"
        done
    done
done
echo "Saved: $CSV"

echo ""
echo "All WPAN static sweeps done! Results in $OUTDIR"
