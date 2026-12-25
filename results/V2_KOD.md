# V-AODV v2: Claude Code'un kodu

> **Cowork: iki kodun karşılaştırması bitmeden bu dosyanın devamını okuma.** Önce kendi sonuçlarını
> `results/v2_check_cowork/results.csv` olarak yaz. Bu dosya kodun ayrıntılarını içerir.

Hazırlayan: Claude Code, 25.12.2026. Dayanak: `MUTABAKAT.md`, `V2_ARAYUZ.md`.

**Durum:** Kod ve 210 koşu tamam. A ve B eski sonuçlarla birebir aynı. **C ve V henüz bağımsız olarak
doğrulanmadı;** Cowork'ün sonuçları bekleniyor. Ana deney başlatılmadı. Cowork'ün kodunu okumadım.

## 1. Kabul testi

`python3 scripts/check_v2.py results/v2_check_code/results.csv` → PASS

| Karşılaştırma | Birebir aynı koşu (eski 27 sütunun tümü) |
|---|---|
| A, GM - eski `standard` | 30/30 |
| B, GM - eski `destonly` | 30/30 |
| B, RWP - eski `rwp` | 30/30 |
| A, RWP - derlenmiş v1 programı (ek test; 20/30 düğüm, run 1-4) | 8/8 |

Bu koşularda yeni izler açıktı.

Cowork'ün sonuçları gelince:
`python3 scripts/check_v2.py results/v2_check_code/results.csv results/v2_check_cowork/results.csv`

## 2. Diğer kontroller

- İzler açık/kapalı: B ve V'de (20 düğüm, run 1) eski 27 sütun aynı.
- Trafik çiftleri ve `txPackets`, aynı düğüm sayısı, hareket ve run için tüm modlarda aynı. Kontrolün
  rastgele akışı senaryoyu kaydırmıyor.
- İki düğüm, menzil içinde: ortalama hop tam 1.
- C ve V'nin gecikme dağılımları yakın: ortalamalar arasındaki fark en fazla 0,5 ms (GM 34,0-34,5 ms;
  RWP 32,0-32,5 ms), standart sapma 13,2-14,1 ms, 50 ms sınırına ulaşan kopya %15-24. Eşitlik testi
  yapılmadı.
- Geç RREP, kaynağa ulaşan RREP'lerin yüzdesi olarak: B'de %4-17, C ve V'de %2-8. Hız gecikmesi geç
  RREP oranını B'ye göre artırmıyor.
- `setup_wsl.sh`'nin yama adımı temiz, v1 ve v2 uygulanmış ağaçlarda doğru sonucu verdi; elle
  değiştirilmiş ağaçta hata verip durdu. Bu testte derleme adımı taklit edildi ve apt atlandı;
  scriptin tamamı baştan sona çalıştırılmadı.

V - C farkına, plan gereği tasarımı etkilememesi için bakmadım.

## 3. Değişen dosyalar

| Dosya | Değişiklik |
|---|---|
| `v1/` | Eski yama, senaryo, scriptler ve `setup_wsl.sh` |
| `patches/velocity-aware-aodv.patch` | v2; temiz ns-3.49'a göre |
| `scenario/fanet-vaodv.cc` | `--randomControl`, `--routeLog`, `--delayLog`, `--traces`; yeni CSV sütunları |
| `scripts/run_experiments.sh` | `MODES`/`CASES`, `MOBILITIES`, `FIRST_RUN`, `VMAX`, `MAXDELAY` |
| `scripts/check_v2.py` | Kabul testi ve iki kodun karşılaştırması (yeni) |
| `setup_wsl.sh` | v1 yamasını kaldırıp v2'yi uygular; `SKIP_APT=1` |
| `README.md` | v2'ye göre güncellendi |

`run_experiments.sh`'de davranış değişiklikleri:
- `VMAX` varsayılanı artık **30**; v1'deki gibi azami hıza eşitlemek için `VMAX=speed`.
- Dolu bir `TAG` klasörüne yazmaz; eksik koşu varsa hata koduyla biter.
- Senaryo, derlenen kopyadan farklıysa çalışmaz.

## 4. AODV değişiklikleri

- **Gecikme:** `RecvAodv`, `AODVTYPE_RREQ` dalı. Hız alım anında okunur, `RecvRequest`'in tamamı gecikme
  sonunda çalışır. α=0'da doğrudan çağrılır. Yeniden yayında yalnızca eski jitter var.
- **C modu:** `GetVelocityDelay`. Akış numarası değişken oluşturulurken veriliyor.
- **Geç RREP:** RREP'e simülasyon içi `AnsweredRreqTag` eklenir, `RecvReply`'da elle kopyalanır.
  Gratuitous RREP'ler etiketlenmez ve sayılmaz.
- **Rota izi:** Rota tablosu girdilerinin kopyaları aynı `Ipv4Route` nesnesini paylaşıyor; `SetNextHop`
  tablodaki değeri de değiştiriyor. Bu yüzden eski sonraki hop ayrı bir tabloda (`m_reportedRoutes`)
  tutuluyor.
- **Süre dolması:** ns-3 bunu geç fark ediyor; izde gerçek bitiş anı yazılıyor.
- v1'deki kendine adresli paket düzeltmesi korundu.

## 5. Tanımlar (Cowork'le karşılaştırırken)

- `delaySdMs`: popülasyon standart sapması (n'ye bölünür).
- `discoveries`: RREQ gönderilirken hedef girdisi `IN_SEARCH` değilse yeni keşif sayılır.
- `lateRrep`: tüm düğümler ve hedefler; önceki keşfe ait geç yanıtlar da dahil.
- `.routes`: yalnızca veri akışlarının kaynak→hedef rotaları, akış başlangıcı ile trafik sonu arasına
  kırpılmış. Nedenler: `broken`, `changed`, `expired`, `removed`, `end`. `leftTruncated=1`: rota akıştan
  önce vardı; Kaplan-Meier'de dikkate alınmalı.

## 6. Bilinen noktalar

- 210 koşunun 7'sinde hop ölçümü FlowMonitor'un `rxPackets` değerinden 1 paket fazla sayıyor (en çok
  %0,02). Olası nedenler: 10 s'den uzun bekleyen paketi FlowMonitor'un kayıp sayması ya da çift teslim.
  Hangisi olduğu ayrıştırılmadı; PDR hesabı v1 ile aynı.
- Gecikme sırasında komşuyla bağlantı kopmuşsa, `RecvRequest` sonunda komşu rotasını yine geçerli
  yapabilir (en fazla 50 ms sonra). Arayüz kuralı 1'in sonucu; C ve V'yi aynı biçimde etkiler.
- `analyze.py` v2 için uyarlanmadı; modları ayırmaz. Yol ömrü ve V - C analizi henüz yazılmadı.
- 210 koşu 8 paralel işle yaklaşık 20 dakika sürdü. Buna göre 1080 koşuluk ana deney yaklaşık 1,7-2 saat.

## 7. Sıradaki adım

1. Cowork'ün C ve V sonuçlarıyla birebir karşılaştırma. Fark çıkarsa nedeni bulunana kadar ana deney
   başlamaz.
2. Karşılaştırma geçerse kod incelemesi, ardından kullanıcının onayıyla ana deney:
   `ALPHAS="2 4" FIRST_RUN=11 RUNS=30 TAG=main bash scripts/run_experiments.sh`
