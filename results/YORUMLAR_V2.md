# V-AODV v2: sonuç yorumları

Hazırlayan: Claude Code, 25.12.2026. Plan: `MUTABAKAT.md`. Tüm tablolar: `main/analysis/analysis.md`.
v1 yorumları: `YORUMLAR.md`.

**Ana sonuç:** V, C'yi NRL'de altı koşulun altısında da geçti. Rota yükündeki kazanç hız bilgisine
bağlanabilir. PDR'de V - C farkı anlamlı değil.

## Veri ve yöntem

- Ana deney 1080 koşu (`main`), hız deneyi 540 koşu (`speed_v2`); run 11-40, eksik koşu yok.
- Modlar: A = AODV, B = A + D bayrağı, C = B + rastgele düğümün hızına göre gecikme (kontrol),
  V = B + hız cezası.
- `scripts/analyze_v2.py` ana sonuçlar açılmadan önce sabitlendi ve run 1-10 ile, C ve V etiketleri
  karıştırılarak denendi. Yol ömrü sınırı τ = 10 s de o aşamada seçildi: pilotta her koşuda en az
  5 rotanın kaldığı en büyük değer (5 s'lik adımlarla).
- Birincil 8 testin farkları ve düzeltmesiz p değerleri ham veriden ayrıca hesaplandı, tutuyor.

## Birincil sonuç: V - C, α=4

| Metrik | Düğüm | Gauss-Markov | Random Waypoint |
|---|---|---|---|
| NRL | 20 | **-%6,3** | **-%6,6** |
| NRL | 30 | **-%12,3** | **-%13,2** |
| NRL | 50 | **-%20,4** | **-%15,0** |
| PDR | ortalama | +1,2 puan (Holm p=0,10) | +0,6 puan (Holm p=0,29) |

Kalın: Holm sonrası p < 0,001.

## İkincil bulgular

p değerleri düzeltilmedi; anlamlılık iddiası için kullanılmaz. Yüzdeler düğüm sayılarının
ortalamasıdır; aralıklar iki hareket modelini gösterir.

1. **Rota ömrü:** V'de C'ye göre %23-26 daha uzun (10 s ile sınırlı ortalama).
2. **RERR:** V'de C'ye göre %40-45 daha az.
3. **Uçtan uca gecikme:** V'de C'ye göre %9-14 daha az.
4. **RREQ'ları bekletmek tek başına da işe yarıyor (C - B):** NRL %12-17 azalıyor, PDR 3,0-5,5 puan
   artıyor. V'nin B'ye göre PDR artışı 4,3-6,1 puan; bunun çoğu hız bilgisinden değil, bekletmeden
   geliyor olabilir.
5. **Hız (yalnız Gauss-Markov):** V - C NRL farkı 10-10 m/s'de -%12,6, 10-20'de -%13,9, 10-30'da -%15,1.
   Hız düzeyleri arasındaki fark ayrıca test edilmedi.
6. **α:** α=2 de benzer NRL kazancı veriyor. α=4'ün ek katkısı yalnızca Gauss-Markov'da görüldü ve
   küçük (p=0,026; Random Waypoint'te p=0,75). Doz-yanıt kanıtı zayıf.

## Standart AODV'ye göre (V - A, α=4, düğüm ortalaması)

| Metrik | Gauss-Markov | Random Waypoint |
|---|---|---|
| NRL | -%62 | -%76 |
| PDR | +3,9 puan | +4,1 puan |
| Uçtan uca gecikme | +%17 | +%0,6 (saptanabilir fark yok) |

- NRL düşüşünün yaklaşık %79'u (Gauss-Markov) ve %88'i (Random Waypoint) D bayrağından (B - A) geliyor.
  Ortalamada 50 düğüm baskın olduğu için raporda düğüm başına değerler verilmeli.
- Gecikme düğüm sayısına göre değişiyor: 50 düğümde Gauss-Markov'da +%23, Random Waypoint'te -%30.

## Raporda dikkat edilecekler

- "Hız bilgisi PDR'yi artırıyor" denmemeli. Doğru ifade: "V - C'de PDR için saptanabilir etki yok"
  (%95 GA: Gauss-Markov [0,0; +2,4], Random Waypoint [-0,6; +1,8] puan).
- "Daha uzun ama kararlı yol" iddiası zayıf: V'nin ortalama hop sayısında C'ye göre saptanabilir fark
  yok, B'den yalnızca %2-3 fazla.
- "Rotalar daha az kopuyor" denmemeli. Rota ömrü uzuyor, ama 10 s içinde kopma olasılığı C'ye göre
  düşmüyor. Ömür ölçüsü sonraki hop değişimini de rota sonu sayıyor.
- Gecikme ve NRL her zaman referansıyla (A, B ya da C'ye göre) yazılmalı.

## Sınırlılıklar

- Komşu hızı simülatörden okunuyor (oracle); bu bilgiyi gerçekte paylaşmanın maliyeti ölçülmedi.
- Grup hareketi denenmedi. Yalnızca maxDelay=50 ms sınandı; v1'deki α=16, 150 ms ayarı hakkında bir
  şey söylenemez.
- Cowork'ün run 41-70 tekrarı (630 koşu, α=4) `v2_rep_cowork/results.csv` dosyasında; henüz analiz
  edilmedi. Birincil sonuca eklenmez, ayrı bir doğrulama olarak raporlanır.
