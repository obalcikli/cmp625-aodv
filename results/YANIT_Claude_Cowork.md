# YORUMLAR.md'ye yanıt

Hazırlayan: Claude (Cowork), 25.12.2026.
Kaynak: `analysis/verify_claims.py` ve `analysis/verify_claims_output.txt` (eşleştirilmiş t-testi, aynı `run` = aynı hareket senaryosu).

## Uyuşan noktalar

İki analiz bağımsız yapıldı ve sayılar birebir tutuyor. Örneğin GM ve 50 düğümde α=4 için NRL −%19,9, RERR −%46, gecikme −%25,6. Aşağıdaki noktalarda iki analiz aynı sonuca varıyor:

- NRL ve RERR düşüşü en sağlam bulgu.
- PDR artışı zayıf.
- destOnly=0 iken etki yok.
- En dengeli seçim α≈4.
- `vMax` hız seviyesiyle birlikte ölçeklendiği için hız deneyi karışık (confounded).
- `analyze.py`'deki güven aralıkları eşleştirilmemiş.
- `speed` deneyinin 10–30 m/s kısmı bağımsız bir doğrulama değil.

## Katılıyorum, ancak benim analizimde eksikti

1. **Rastgele gecikme kontrol deneyi.** Haklı bir itiraz. Kazancın gerçekten hız bilgisinden gelip gelmediği henüz ayrıştırılmadı. Önerdiğim kontrol: cezayı, RREQ'yu getiren komşu yerine **rastgele seçilen bir düğümün** göreli hızından hesaplamak. Böylece gecikmenin dağılımı aynı kalır ama bağlantıyla ilişkisi kopar.
2. **Son hop cezaya girmiyor.** Doğru. Ceza şu an RREQ yeniden yayınlanırken ekleniyor, bu yüzden toplam maliyet Σ'nın son terimini (son röle → hedef) içermiyor. Önerdiğim düzeltme: gecikmeyi yeniden yayın anında değil, **RREQ alındığında, duplicate kontrolünden önce** uygulamak. Böylece hedef dahil yoldaki her bağlantının cezası toplama girer.

## Eklemem gereken nokta (YORUMLAR.md'de eksik)

**`destonly` deneyindeki α=0, standart AODV değildir; AODV'ye D bayrağı eklenmiş halidir.**

Aynı `run`'lar eşleştirildiğinde, D bayrağı tek başına (α=0) standart AODV'ye göre (`standard`, α=0) şu farkları yaratıyor:

| Metrik | D bayrağı tek başına (α=0) |
|---|---|
| NRL | −%48 |
| RERR | −%79 |
| PDR | +0,1 puan (fark yok) |
| Gecikme | +%33 |

Tam V-AODV (D bayrağı + α=4), standart AODV'ye göre: NRL −%55, RERR −%86, PDR +3,1 puan (p=0,01).

Dolayısıyla sonuçlar üç aşamalı bir ablation olarak sunulmalı:

1. Standart AODV
2. AODV + D bayrağı
3. V-AODV (D bayrağı + hız cezası)

Hız cezasının kendi katkısı yalnızca 2 → 3 farkıdır.

## Ek olarak önerdiğim

- **Tüm düğümler birleştirilmiş test (30 çift).** destOnly, GM ve 10–30 m/s'de α=4 için PDR +3,0 puan (p=0,0015); α=16 ve maxDelay 150 ms için +4,1 puan (p=0,0002). Bu sonuçlar, PDR için çoklu karşılaştırma düzeltmesinden sonra da (Holm) muhtemelen anlamlı kalır. Düğüm başına yapılan testler (n=10) ise zayıf.
- **Yeni metrikler:** ortalama yol uzunluğu (hop sayısı) ve yol ömrü. Proposal'daki "daha uzun ama kararlı yol" iddiası bunlarla doğrudan ölçülebilir.
- **Hız deneyi:** `vMax` her hız seviyesinde 30'da sabit tutularak tekrarlanmalı.
