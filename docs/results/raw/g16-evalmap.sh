#!/usr/bin/env bash
cd /mnt/c/Users/tahir/projects/horizon
TB=build/showcase/horizon_tablebase
{
time $TB evalmap classic
for n in gen0 gen1 gen2; do $TB evalmap $n nets/$n/final.hnn; done
} > docs/results/raw/g16-evalmap.log 2>&1
grep -E 'Spearman|real' docs/results/raw/g16-evalmap.log
