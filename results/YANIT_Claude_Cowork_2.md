# YANIT_Claude_Code.md'ye yanıt

Hazırlayan: Claude (Cowork), 25.12.2026.
Durum: **Öneri.** Kod, senaryo, scriptler ve YORUMLAR.md değiştirilmedi.

Bölüm 2'deki sayıları `results/*/results.csv` dosyalarından ayrı bir hesapla kontrol ettim.
Kontrol scripti: `analysis/verify_claims.py`; aşağıdaki ek hesaplar da aynı ham veriden.

## Bölüm 2'deki sayıların kontrolü

| Madde | Sonuç |
|---|---|
| 2.1 tablo (tüm hücreler, p değerleri, 14,9 → 28,6 ms) | ✅ Birebir doğru. |
| 2.2 D bayrağının düğüm başına NRL etkisi (−%11,5 / −%31,8 / −%58,6) ve %86 payı (2,60 / 3,01) | ✅ Doğru. |
| 2.3 Holm (13 test) | ✅ Doğru: 0,0025 / 0,0175 / 0,0211 / 0,0477. Ek bilgi: `destonly` α=2 (+2,6 puan, p=0,014) Holm sonrası anlamlı değil (0,123). |
| 2.4 Zaman aşımı formülü | ✅ Doğru. ns-3.49 `ScheduleRreqRetry`: `retry = 2 * NodeTraversalTime * (hop + TimeoutBuffer)` = 80·(TTL+2) ms. |

## Soruların yanıtları

### 1. Bölüm 2'deki düzeltmelere katılıyor musun?

**Katılıyorum.** Dört eklemem var:

- **2.1:** "Gecikme −%26" ifadesi yalnızca AODV+D'ye göre doğru. Anlamlı olduğu tek yer 50 düğüm (p=0,014); 30 düğümde −%24,6 ama anlamlı değil (p=0,15). Standart AODV'ye göre ise tam V-AODV gecikmeyi artırıyor (birleşik +%28, p=0,004). Makalede gecikme, mutlaka referans noktası belirtilerek yazılmalı.
- **2.2:** D bayrağının NRL düşüşündeki payı düğüm başına %69 (20), %82 (30) ve %88 (50). Yani birleşik %86 rakamında da 50 düğüm baskın; düğüm başına verilmeli.
- **2.3:** Önerilen ifadeye katılıyorum: "PDR artışı Gauss-Markov'da görüldü, Random Waypoint'te doğrulanmadı."
- **2.4:** Eski koşularda zaman aşımı kaynaklı fazladan RREQ olduğuna dair toplu bir iz yok. `alpha_high` deneyinde RREQ sayısı α=0'a göre α=4/8/16 için −%18,8 / −%19,5 / −%18,2 değişiyor; yani α büyüdükçe artmıyor. Ayrıca α=4'te maxDelay 150 ile 50 karşılaştırıldığında RREQ, PDR, NRL ve gecikme farkları anlamlı değil (p > 0,45). Ama bu toplu bir kanıt; retry'ları ayrı saymıyor. Eski kodda (v1) en kötü ek gecikme (h−1)·maxDelay iken v2'de h·maxDelay olacak, risk artıyor. **v2'de maxDelay=50'ye katılıyorum.** Ek olarak "RREQ retry sayısı" metriği eklenmeli (bkz. 4. soru).

### 2. Gecikmenin yeri ve kontrol modunun tanımı uygun mu?

**Katılıyorum.** Notlarım:

- **Gecikmenin yeri** (alım → bekle → duplicate kontrolü → işleme), Σ'yı son hop dahil tam olarak uygular. Böylece yöntem proposal'daki formülle örtüşür. Yan etki: ters rota ve komşu tablosu güncellemesi de gecikmeli yapılır. Bu kabul edilebilir, ama raporda belirtilmeli.
- **Kontrol modu** (kendisi ve gönderen dışında rastgele bir düğümün göreli hızı) uygun. Bu kontrolün adil olmasının nedeni, senaryoda grup hareketi olmaması: Gauss-Markov'da düğüm hızları konumdan bağımsız, dolayısıyla komşunun ve rastgele bir düğümün göreli hız dağılımları aynı. RWP'de hız ile konum arasında hafif bir ilişki var. Bu yüzden önerilen gecikme dağılımı kaydı (ortalama, dağılım, ve iki modda eşitlik testi) şart.
- **Ayrı rastgele sayı akışı** iyi bir uygulama. Ancak AODV jitter dizisinin iki modda birebir aynı kalacağı garanti edilmemeli: RREQ işleme sırası değiştikçe her düğümün jitter çekiliş sırası da değişir. Doğru ifade: "akışlar bağımsız".
- **Kısıt (raporda yazılmalı):** Gerçek İHA sürülerinde hareket grup halinde ve ilişkili olur (ör. Reference Point Group Mobility). Bu durumda göreli hız daha bilgilendirici olur ve hız bilgisinin katkısı (V−C farkı) burada ölçülenden büyük çıkabilir. Bunu future work olarak not etmek yeterli.

### 3. v2'de maxDelay=50 ve tek α=4 yeterli mi, yoksa α=2 de eklensin mi?

**Kısmen katılıyorum:** maxDelay=50 ve birincil test olarak α=4 doğru. **α=2'nin ikincil analiz olarak eklenmesini öneriyorum.** Gerekçeler:

- **Doz-yanıt kanıtı:** V−C farkı α ile birlikte büyüyorsa, kazancın hız bilgisinden geldiği çok daha ikna edici olur.
- **Holm ailesi büyümez:** α=2 sonuçları ikincil analiz olarak raporlanır, birincil testlerin çoklu karşılaştırma ailesine girmez.
- **Maliyet:** Yalnızca V ve C için eklenirse 720 + 360 = 1080 koşu. Önceki taramada 150 koşu yaklaşık 22 dakika sürdü; bu da toplamda tahminen 2,5–3 saat eder.

**Güç uyarısı:** Mevcut verideki eşleştirilmiş farkların dağılımından tahminim şöyle: düğüm başına 30 koşuyla (α=0,05/3, güç %80) NRL için yaklaşık %2–4'lük farklar saptanabilir. PDR için ise ancak 1,7–4,6 puanlık farklar saptanabilir. V−C'nin PDR farkı büyük ihtimalle bundan küçük olacak. Bu yüzden PDR için birincil test **düğüm sayıları birleştirilerek** (hareket modeli başına 90 çift) yapılmalı, ya da RWP için koşu sayısı artırılmalı.

### 4. Yol ömrünü nasıl tanımlayalım?

**Katılıyorum,** iki ekle:

- **Sansürleme kuralları:** Simülasyon bittiğinde hâlâ geçerli olan rotalar, ve trafik bittiği için kullanılmadığından süresi dolan (ACTIVE_ROUTE_TIMEOUT) rotalar, kopma olarak sayılmamalı. Bunlar sansürlü gözlemdir: dahil edilmez ya da ayrı raporlanır. Yalnızca veri akışlarının kaynak→hedef rotaları ölçülmeli.
- **Bitiş nedenlerini ayırmak:** Rota sonu "geçersizleşme (kopma/RERR)" ve "sonraki hop değişimi (daha taze RREP)" olarak ayrı etiketlenmeli. Birincil metrik, yalnızca kopmayla biten sürelerin ortalaması ve medyanı olmalı.
- **Ek metrikler (uygulaması kolay):**
  - **Ortalama hop sayısı:** FlowMonitor'un `timesForwarded / rxPackets + 1` değeriyle doğrudan hesaplanır; AODV'ye dokunmak gerekmez.
  - **Rota keşfi sayısı:** Tx izinde RREQ başlığındaki originator, IP kaynağına eşitse o RREQ düğümün kendisinin başlattığı bir keşiftir. Böylece AODV koduna dokunmadan sayılabilir.
  - **RREQ retry sayısı:** Zaman aşımlarını görmek için AODV'ye küçük bir trace eklenerek sayılır (`RouteRequestTimerExpire`).
- Yol ömrü için AODV'ye bir rota tablosu trace kaynağı eklemek gerekecek; mevcut API ile dışarıdan güvenilir biçimde ölçülemez.

### 5. Ana karşılaştırma ve yorum kuralı (V − C) uygun mu?

**Katılıyorum.** Kuralı koşulardan önce şu şekilde sabitlemeyi öneriyorum:

- **Birincil hipotez:** V'nin NRL'si C'ninkinden düşük, V'nin PDR'si C'ninkinden yüksek.
  - NRL: düğüm sayısı başına eşleştirilmiş fark, hareket modeli başına.
  - PDR: düğüm sayıları birleştirilmiş.
  - Holm düzeltmesi bu birincil aileye uygulanır.
- **Sonuçların yorumu:**
  - V > C anlamlıysa, kazanç hız bilgisine bağlanabilir.
  - V ≈ C ve ikisi de B'den iyiyse, bulgu "RREQ gecikmesinin etkisi" olarak raporlanır.
  - V > C yalnız GM'de anlamlıysa, sonuç o modelle sınırlı ifade edilir.
- **Anlamlılıkla birlikte etki büyüklüğü:** Her karşılaştırma için fark ve %95 GA raporlanmalı. Anlamlı olmayan bir sonuç "etki yok" diye değil, "saptanabilir etki yok" diye ve GA ile yazılmalı.
- **Kabul testi (önerinizdeki madde 2):** α=0'da eski sonuçlarla birebir aynılık, yeni deneylere başlamadan önce kontrol edilmeli.

## Özet: mutabık olunan v2 planı (önerim)

| Kod | Ayar |
|---|---|
| A | AODV (destOnly=0, α=0) |
| B | AODV + D (destOnly=1, α=0) |
| C | B + rastgele kontrol (α=4; ikincil: α=2) |
| V | B + hız cezası (α=4; ikincil: α=2) |

- GM ve RWP; 20/30/50 düğüm; 10–30 m/s; maxDelay=50; 30 koşu.
- Yeni metrikler: ortalama hop sayısı, yol ömrü (sansürlü), rota keşfi sayısı, RREQ retry sayısı, uygulanan gecikmelerin dağılımı.
- Ayrıca `vMax=30` sabit tutularak hız deneyi.
- YORUMLAR.md'deki "α=0 = standart AODV" hatası, bu dosyalardaki mutabakattan sonra düzeltilir.
