# CMP625 – Velocity-Aware AODV for FANETs (ns-3.49)

Bu klasör, proposal'daki çalışmanın ns-3 üzerindeki tam implementasyonunu içerir.

```
Project/
├── setup_wsl.sh                      # Tek komutla kurulum (WSL/Ubuntu)
├── patches/velocity-aware-aodv.patch # AODV modülüne yapılan değişiklik
├── scenario/fanet-vaodv.cc           # 3D FANET simülasyon senaryosu
├── scripts/run_experiments.sh        # Paralel deney koşturucu
├── scripts/analyze.py                # v1 sonuçları için özet ve grafikler (v2'ye uyarlanmadı)
├── v1/                               # Eski (v1) yama, senaryo ve scriptler
└── ns-3.49/                          # (setup_wsl.sh tarafından indirilir)
```

## 1. Kurulum (WSL Ubuntu terminalinde)

```bash
cd /mnt/d/Dersler/Cmp625/Project
bash setup_wsl.sh
```

Script; derleyici/araçları kurar, ns-3.49'u indirir, AODV yamasını uygular, senaryoyu
`scratch/` altına kopyalar ve derler. İlk derleme makineye göre 10–30 dk sürebilir.

> `/mnt/d` üzerinde derleme yavaştır. Daha hızlı derleme için ns-3'ü Linux tarafına
> kurabilirsin: `NS3_DIR=~/ns-3.49 bash setup_wsl.sh` (proje dosyaları D:\ altında kalır,
> scriptler ns-3'ün yerini `.ns3dir` dosyasından bulur).
>
> Scriptleri Windows'ta düzenlersen satır sonlarının **LF** kalmasına dikkat et
> (VS Code'da sağ alttaki CRLF → LF). CRLF olursa bash `$'\r': command not found` hatası verir.

## 2. Tek bir simülasyon

```bash
cd ns-3.49        # veya ~/ns-3.49
./ns3 run "fanet-vaodv --destOnly=0 --alpha=0"                    # A: standart AODV
./ns3 run "fanet-vaodv --destOnly=1 --alpha=0"                    # B: AODV + D bayrağı
./ns3 run "fanet-vaodv --destOnly=1 --alpha=4 --randomControl=1"  # C: B + rastgele kontrol
./ns3 run "fanet-vaodv --destOnly=1 --alpha=4"                    # V: B + hız cezası
./ns3 run "fanet-vaodv --help"                                # tüm parametreler
```

Önemli parametreler:

| Parametre | Varsayılan | Açıklama |
|---|---|---|
| `--alpha` | 0 | Hız cezası ağırlığı α. 0 = hız cezası yok (`destOnly=0` ile standart AODV) |
| `--randomControl` | 0 | 1 → gecikme, gönderen yerine rastgele bir düğümün hızından hesaplanır |
| `--vMax` | 30 | Normalizasyon için V_max [m/s] |
| `--delayUnitMs` | 10 | Birim ceza başına RREQ işleme gecikmesi [ms] |
| `--maxDelayMs` | 50 | Hız gecikmesinin üst sınırı [ms] |
| `--destOnly` | 0 | 1 → yalnızca hedef RREP üretir (D bayrağı) |
| `--nNodes` | 30 | UAV sayısı |
| `--mobility` | gm | `gm` = 3D Gauss-Markov, `rwp` = 3D Random Waypoint |
| `--minSpeed/--maxSpeed` | 10/30 | UAV hız aralığı [m/s] |
| `--areaX/Y/Z` | 1500/1500/300 | Simülasyon hacmi [m] |
| `--range` | 500 | Radyo menzili [m] |
| `--nFlows`, `--packetRate`, `--packetSize` | 10, 4, 512 | UDP CBR trafiği |
| `--simTime` | 200 | Simülasyon süresi [s] (trafik 20. saniyede başlar) |
| `--run` | 1 | Tekrar numarası (RngRun) |
| `--out` | results.csv | Sonuç satırının ekleneceği CSV |
| `--routeLog`, `--delayLog` | boş | Rota ömürleri ve gecikme histogramı için CSV dosyaları |
| `--traces` | 1 | 0 → v2'de eklenen ölçümler kapatılır |
| `--progress` | 0 | N > 0 ise her N simülasyon saniyesinde ilerleme yazar |

Her koşu ekrana ve CSV'ye şunları yazar: PDR, ortalama uçtan uca gecikme, throughput,
RREQ/RREP/RERR/RREP-ACK sayıları ve normalized routing load (kontrol paketi / teslim edilen
veri paketi).

## 3. Deneyler

```bash
cd /mnt/d/Dersler/Cmp625/Project
QUICK=1 bash scripts/run_experiments.sh                        # kısa deneme
# Ana deney: A/B/C/V, GM+RWP, run 11-40, α=4 ve ikincil α=2
ALPHAS="2 4" FIRST_RUN=11 RUNS=30 TAG=main bash scripts/run_experiments.sh
```

Seçenekler (`MODES`, `MOBILITIES`, `CASES`, `NODES`, `ALPHAS`, `FIRST_RUN`, `RUNS`, `VMAX` ...)
scriptin başında açıklanmıştır. `VMAX` varsayılan olarak 30'da sabittir; v1'deki gibi azami hıza
eşitlemek için `VMAX=speed`. Her koşu `JOB_TIMEOUT` (3600 s) ile sınırlıdır; eksik koşu varsa script
hata ile biter. İçinde sonuç bulunan bir `TAG` yeniden kullanılamaz.

Deney planı `results/MUTABAKAT.md`, iki bağımsız kodun ortak kuralları `results/V2_ARAYUZ.md`
dosyasındadır. `analyze.py` modları ayırmaz; v2 sonuçlarında kullanmayın.

## 4. AODV'de neyi değiştirdik? (v2)

Dosyalar: `src/aodv/model/aodv-routing-protocol.{h,cc}`, `src/aodv/model/aodv-rtable.{h,cc}`,
`src/aodv/CMakeLists.txt`.

- Attribute'lar (`ns3::aodv::RoutingProtocol::...`): `VelocityAlpha`, `VelocityMax`,
  `VelocityDelayUnit`, `VelocityMaxDelay`, `VelocityRandomControl`.
- Alınan her RREQ kopyası, duplicate kontrolünden **önce**
  `min(α · |v_self − v_prev| / V_max · DelayUnit, MaxDelay)` kadar bekletilir. Böylece hedefe giden
  son hop da cezaya girer. (v1'de gecikme yeniden yayındaydı ve son hop'u kapsamıyordu; v1'in α>0
  sonuçları v2 ile yeniden üretilemez.)
- `VelocityRandomControl`: hız, gönderen yerine rastgele bir düğümden okunur (kontrol deneyi).
- Komşunun hızı ns-3 `MobilityModel`'inden okunur (simülasyon "oracle" varsayımı; gerçekte
  GPS + HELLO ile paylaşılırdı).
- Yalnızca ölçüm yapan izler: `RreqDelay`, `RreqOriginated`, `RreqTimeout`, `RrepAtOrigin`,
  `RouteEvent`. Paket formatı ve protokol davranışı değişmez.
- `alpha = 0` iken kod standart AODV ile (aşağıdaki hata düzeltmesi dışında) aynı davranır.

- **ns-3.49 hata düzeltmesi (yamada ayrıca var):** AODV kuyruğu dolunca düşürülen bir paket
  için kaynağa ICMP "no route" üretiliyor; kaynak düğümün kendisi olduğunda bu ICMP de
  rota aramasına giriyor ve aynı simülasyon anında sonsuz döngü oluşuyordu (simülasyon
  ~51. saniyede takılıyordu). `RouteInput` içinde düğümün kendine adreslenmiş ertelenmiş
  paketler artık sessizce düşürülüyor. Bu düzeltme α=0 dahil tüm koşularda aktif, yani
  karşılaştırma adil.

Yamayı geri almak için: `cd ns-3.49 && git apply -R ../patches/velocity-aware-aodv.patch`.
