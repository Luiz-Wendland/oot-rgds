# Historical hardware evidence

- [Development retrospective: why this approach was selected](architecture.md)
- [Earlier hardware and architecture experiments](legacy-experiments.md)

These reports and files are retained in this repository, independent of the earlier development tracker. The logs and archives are exact Git blob copies; their original SHA-256 values, where recorded, remain in the reports. Archive member names were screened for ROM, save and executable extensions; the full payloads were not independently privacy-audited.

- [Report 1: RG DS Plus: logo da Nintendo invertida, segunda tela inoperante e saída antes do gameplay](report-1.md)
- [Report 3: P2.1.1: benchmark no RG DS Plus — seis presets em três mapas](report-3.md)
- [Report 4: P2.1.2/P2.1.3: fragmentos como gargalo e validação de timer queries no RG DS Plus](report-4.md)
- [Report 5: RG DS Plus P2: áudio falha e imagem pisca quando o alvo de FPS não se sustenta](report-5.md)
- [Report 6: RG DS Plus P2: cold-start asset progress not visible on lower screen with prep hotfix 049977d](report-6.md)
- [Report 7: P2.R no RG DS Plus: admissão preditiva derruba a cadência; desativá-la recupera o desempenho anterior percebido](report-7.md)

## Other local records

- [Historical consolidation plan](consolidation.md)
- [GPU overlay report](gpu-overlay.md)
- [Recorded historical CI run IDs](ci-records.md)
- [Legacy preparation repack](legacy-prep-hotfix.md)
- [Archived P1 paired benchmark workflow](p1-perf-audit.yml.txt) (historical only; frozen source revisions are not present here, so this workflow is no longer active. Current regressions use the locally retained evidence.)

## Local evidence

| File | Original Git blob SHA | Historical source revision |
| --- | --- | --- |
| [oot-p21.1-rgds-plus-logs.zip](../../../evidence/oot-p21.1-rgds-plus-logs.zip) | `05c4e5cfb5d0bd894efb646f922a1b2ad2e4e7fe` | `7963295827ffb2d2998749d2c4e42c8dfea4e0eb` |
| [oot-p213-rgds-plus-perfil-logs.zip](../../../evidence/oot-p213-rgds-plus-perfil-logs.zip) | `80fb56b7af6423a8bf82f75cd9d793d11c5a597f` | `406b7a6bd97355a96d878da7430e5467a76cbbbc` |
| [oot-p2-7db4f8c-prep-hotfix-049977d-rgds-plus.log](../../../evidence/oot-p2-7db4f8c-prep-hotfix-049977d-rgds-plus.log) | `9f908e0ee7be231ee1bf4d59909adf4634d7955c` | `f9457aba79b992e4a51af7a14b8784ddb8c994a5` |
| [oot-p2r-af161d3-rgds-plus-evidence.zip](../../../evidence/oot-p2r-af161d3-rgds-plus-evidence.zip) | `810a0133fdabe0c6e46a648550e525149f2943e5` | `5bb747155c774f0036875530056bfece78012d13` |
| [oot-p2-9c4ae40-gpu-probe-rgds-plus-logs.zip](../../../evidence/oot-p2-9c4ae40-gpu-probe-rgds-plus-logs.zip) | `f56fb856eb81ff8932fc220e07cee4b10146c45a` | `dad28b7d74336dc86b2f93d7c689347cc8ce6935` |

Host swaps are not physical panel FPS. Historical binaries and expired Actions artifacts are not included. A prior result is not approval of the current release.
