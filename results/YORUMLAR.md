# Velocity-Aware AODV: sonuç yorumları

> **Bu dosya v1 sonuçlarını anlatır.** Güncel v2 sonuçları: `YORUMLAR_V2.md`. Aşağıda "henüz yapılmadı"
> denen rastgele gecikme kontrol deneyi v2'de yapıldı; son hop da artık cezaya giriyor.

Hazırlayan: Claude Code, 25.12.2026 (aynı gün Cowork ile mutabakat sonrası düzeltildi). Kaynak: `results/*/raw/*.csv`.
Yöntemin ve parametrelerin açıklaması: `../README.md`.

**Referans:** α=0, `destOnly=0` iken standart AODV'dir; `destOnly=1` iken AODV + D bayrağıdır,
standart AODV değildir.

**Test:** Aynı `run` numaraları eşleştirilip her α, aynı taramadaki α=0 ile iki yönlü
eşleştirilmiş t-testiyle karşılaştırıldı. Yapılandırma başına 10 koşu, 200 s simülasyon.
Çoklu karşılaştırma düzeltmesi yapılmadı.

## Taramalar (hepsi eksiksiz)

| Klasör | Koşu | Ayar |
|---|---|---|
| `standard` | 150 | Gauss-Markov, destOnly=0, α = 0, 0.5, 1, 2, 4 |
| `destonly` | 150 | Gauss-Markov, destOnly=1, α = 0, 0.5, 1, 2, 4 |
| `speed` | 270 | destOnly=1, hız 10-10, 10-20, 10-30 m/s, α = 0, 2, 4 |
| `alpha_high` | 120 | destOnly=1, maxDelayMs=150, α = 0, 4, 8, 16 |
| `rwp` | 90 | Random Waypoint, destOnly=1, α = 0, 2, 4 |

`20261225-102655` yalnızca 4 koşuluk hızlı denemedir; sonuç olarak kullanılmamalı.

## Standart AODV'ye göre (Gauss-Markov, 10-30 m/s)

Üç aşama: AODV → AODV+D (α=0) → V-AODV (D + α=4). NRL kazancının çoğu D bayrağından gelir.

| Düğüm | NRL: yalnız D | NRL: V-AODV | Gecikme: V-AODV |
|---|---|---|---|
| 20 | -%11,5 | -%16,6 | +%16 (anlamlı değil) |
| 30 | -%31,8 | -%38,8 | +%27 (anlamlı değil) |
| 50 | -%58,6 | -%66,9 | **+%91** (14,9 → 28,6 ms) |

## Hız cezasının katkısı: α=4, AODV+D'ye göre (10-30 m/s, maxDelayMs=50)

| Hareket | Düğüm | NRL | RERR | PDR (puan) | Gecikme |
|---|---|---|---|---|---|
| Gauss-Markov | 20 | **-%5,7** | **-%14** | +1,6 | +%18 |
| Gauss-Markov | 30 | **-%10,3** | **-%20** | **+4,6** | -%25 |
| Gauss-Markov | 50 | **-%19,9** | **-%46** | +2,9 | **-%26** |
| Random Waypoint | 20 | **-%6,6** | **-%27** | -0,7 | -%9 |
| Random Waypoint | 30 | **-%12,1** | **-%46** | -1,6 | +%12 |
| Random Waypoint | 50 | **-%15,1** | **-%39** | **+5,9** | **-%11** |

Kalın: p < 0,05.

## Bulgular

1. **NRL ve RERR düşüşü en sağlam bulgu.** İki hareket modelinde de görülüyor; NRL kazancı
   düğüm sayısıyla büyüyor.
2. **α=4 için PDR artışı eğilim düzeyinde, doğrulama bekliyor.** Run ortalamalarıyla (10 değer)
   Gauss-Markov'da +3,0 puan, p=0,009; 13 testlik Holm sonrası p=0,096. Random Waypoint'te
   doğrulanmadı (+1,2 puan, p=0,29). Holm sonrası anlamlı kalan tek ayar α=16, maxDelayMs=150
   (+4,1 puan, Holm p=0,0005).
3. **destOnly=0 iken PDR ve NRL'de anlamlı fark yok.** Olası neden (test edilmedi): ara
   düğümler önbellekten RREP üretip hız gecikmesini devre dışı bırakıyor.
4. **α=4 makul bir denge.** maxDelayMs=150 ile 50 düğümde α=16, PDR'yi 6,8 puan artırıyor
   (p=0,002); ama gecikme 20 düğümde %40, 30 düğümde %27 artıyor. NRL kazancı α=4'ten sonra
   pek büyümüyor. Buradaki farklar AODV+D'ye göredir.
5. **"Hız arttıkça fayda artar" denemez.** 50 düğümde 10-10 m/s'de de NRL %17 düşüyor.
   `vMax` her senaryoda azami hıza eşitlendiği için ceza da ölçekleniyor.

## Sınırlılıklar ve açık konular

- **Kazancın hız bilgisinden geldiği kanıtlanmadı.** Ek gecikme, RREQ yayınlarını zamana
  yayıp çarpışmaları azaltarak da benzer etki yapabilir. Önerilen kontrol deneyi: aynı
  büyüklükte ama hızdan bağımsız, rastgele gecikme. **Henüz yapılmadı;** tasarımı `MUTABAKAT.md`'de.
- **Son hop cezaya girmiyor:** gecikme yalnızca RREQ yeniden yayınlanırken ekleniyor, hedef
  hemen yanıt veriyor.
- Komşu hızı `MobilityModel`'den okunuyor (oracle); gerçek paylaşım maliyeti ölçülmüyor.
- p değeri 0,03-0,05 arasındaki PDR sonuçları kesin kazanç gibi sunulmamalı.
- `speed` içindeki 10-30 m/s sonuçları `destonly` ile aynı koşulardır; bağımsız doğrulama
  sayılmaz.
- `analyze.py` güven aralıklarını eşleştirmeden hesaplıyor; buradaki p değerlerini üretmez.

## Teknik not

pandas/numpy sürüm hatası alınırsa (proje kökünden):
`python3 -s scripts/analyze.py results/<klasör>/results.csv`
