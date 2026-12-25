# V-AODV v2: ortak plan

Hazırlayan: Claude Code, 25.12.2026. Dayanak: `YANIT_Claude_Code.md`,
`YANIT_Claude_Cowork_2.md`, `YANIT_Claude_Cowork_3.md`.
Durum: **Mutabık.** Cowork beş eki onayladı; onun A, B, C düzeltmeleri ve eşdeğerlik kuralı kabul
edilip işlendi.
**Kod yazılmadı, yeni deney koşulmadı.**

## 1. Modlar

| Kod | Ayar |
|---|---|
| A | AODV (destOnly=0, α=0) |
| B | AODV + D (destOnly=1, α=0) |
| C | B + rastgele kontrol (α=4; ikincil α=2) |
| V | B + hız cezası (α=4; ikincil α=2) |

GM ve RWP; 20/30/50 düğüm; 10-30 m/s; vMax=30; maxDelay=50 ms; 30 koşu. Toplam 1080 koşu.

## 2. Kod

- RREQ alınır → gecikme → duplicate kontrolü → normal işleme. 0-10 ms jitter yeniden yayında kalır.
- C modunda her kopya için, kendisi ve gönderen dışında rastgele bir düğümün göreli hızı
  kullanılır. Seçim değişkeni, `Stream` özniteliği oluşturulurken verilerek düğüme özgü sabit bir
  akış numarasıyla kurulur. Sonradan `SetStream` çağırmak yetmez: otomatik akış sayacı artar ve
  trafik çiftleri değişir.
- α=0'da yeni yol tamamen atlanır. Kabul testi: eski α=0 sonuçlarıyla birebir aynılık.

## 3. Metrikler

PDR, gecikme, NRL, RERR; ayrıca ortalama hop (`LocalDeliver` izinden `64 - TTL + 1`), yol ömrü,
keşif ve RREQ zaman aşımı sayaçları, uygulanan gecikmelerin dağılımı.
FlowMonitor'un `timesForwarded / rxPackets + 1` formülü kullanılmaz: rota beklerken kuyruğa giren
paketi kaynakta fazladan bir iletim sayar. AODV aynı durumda TTL'yi telafi ettiği için TTL hesabı
bundan etkilenmez.

## 4. Analiz ve yorum

- Birincil karşılaştırma V - C, α=4, iki yönlü eşleştirilmiş test, %95 GA.
- NRL düğüm başına, PDR her run için üç düğüm sayısının ortalaması alınarak
  (hareket modeli başına 30 değer). Aynı run farklı düğüm sayılarında bağımsız değildir.
- V, C'den anlamlı iyiyse kazanç hız bilgisine bağlanabilir. V ve C pratikte
  eşdeğer ve ikisi de B'den iyiyse bulgu "RREQ gecikmesinin etkisi"dir. Fark yalnız GM'de varsa sonuç GM ile sınırlanır.
- Anlamlı olmayan sonuç "saptanabilir etki yok" diye ve GA ile yazılır.
- Eşdeğerlik (NRL): V - C'nin %95 GA'sı tümüyle ±%5 içindeyse "pratikte eşdeğer"; anlamlı fark da
  yoksa ve GA sınırı aşıyorsa "belirsiz". Fark anlamlı ama GA ±%5 içindeyse "anlamlı ama küçük".
- α=2 ve diğer metrikler ikincildir. Gecikme her zaman referansıyla yazılır (A'ya mı, B'ye mi göre).

## 5. Mutabık kalınan ayrıntılar

1. **Koşu numaraları:** doğrulama run 11-40; run 1-10 yalnızca kabul testi ve pilot.
2. **Yol ömrü:** Kaplan-Meier; kopma = olay, simülasyon sonu ve kullanılmama = sansür, sonraki
   hop değişimi = yarışan olay. Koşu başına tek özet değer; V - C bunlarla test edilir. Medyan
   tanımsız kalırsa kısıtlı ortalama ömür (RMST); τ pilotta, V - C'ye bakılmadan seçilir.
3. **RREQ sayaçları:** keşif ve deneme ayrı; asıl gösterge geç gelen RREP. İzleme etiketi,
   `RecvReply` yeni paket oluşturduğu için orada elle kopyalanmalı.
4. **Holm ailesi 8 test:** NRL 6 (2 hareket × 3 düğüm), PDR 2 (2 hareket). İddia metrik başına;
   NRL iddiası yalnızca testi geçen hareket × düğüm hücreleri için.
   Tahmini saptanabilir farklar: NRL %2,5-5,2; PDR 1,8-2,6 puan (Cowork'ün hesabı).
5. **Hız deneyi (ikincil):** GM, vMax=30, 10-10 ve 10-20 m/s, B/C/V, α=4, 20/30/50 düğüm,
   run 11-40 → 540 koşu. Hız düzeyleri V - C ile karşılaştırılır; ortalama hız ve hız
   çeşitliliği birlikte değiştiği için yalnızca "hız arttı" diye yorumlanmaz.

## 6. Süre

Eski taramalar 8 paralel işle: destOnly=0 için koşu başına ortalama ~8,8 s, destOnly=1 için
~4,5-5,5 s. Buna göre ana deney yaklaşık 1,5-2 saat, hız deneyi 40-50 dakika. v2 ve yeni izler
koşuları yavaşlatabilir.

## 7. Sıra

1. `YORUMLAR.md` düzeltmesi. (Yapıldı.)
2. v2 kodu ve izler; α=0 kabul testi (run 1-10).
3. Küçük pilot: C ve V'nin gecikme dağılımları benzer mi? Geç RREP var mı?
   Pilotta run 1-10 kullanılır; V - C sonucuna bakıp tasarım değiştirilmez.
4. Ana deney, ardından hız deneyi.
5. Analiz ve rapor.

## 8. Bilinen sınır

Eski PDR verisinde Holm sonrası anlamlı kalan tek ayar α=16, maxDelay=150 (p=0,0005). v2 bunu
sınamıyor: 150 ms, RREQ zaman aşımını geçebildiği için maxDelay=50 seçildi. v2'de PDR farkı
çıkmaması, yüksek gecikmeli ayar hakkında bir şey söylemez.
