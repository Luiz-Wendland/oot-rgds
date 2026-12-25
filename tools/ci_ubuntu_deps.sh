#!/usr/bin/env bash
set -euo pipefail
# Restrict these runner-only commands to Ubuntu's signed Noble sources.
[[ ${GITHUB_ACTIONS:-} == true && -s /etc/apt/sources.list.d/ubuntu.sources ]]
options=(-o Dir::Etc::SourceList=/etc/apt/sources.list.d/ubuntu.sources
         -o Dir::Etc::SourceParts=- -o Acquire::Retries=3)
sudo apt-get "${options[@]}" update
sudo apt-get "${options[@]}" install -y "$@"
