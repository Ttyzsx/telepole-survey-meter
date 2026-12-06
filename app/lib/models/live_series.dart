import 'dart:math' as math;

import 'reading.dart';

/// ค่าที่กราฟสดพล็อต
enum TrendMetric {
  /// ค่าที่บอร์ดส่งมา (CPM) — มีทุก firmware
  cpm,

  /// พัลส์ดิบรายวินาที — มีเฉพาะ firmware ที่ส่งช่อง CPS มาด้วย
  cps,
}

/// หนึ่งจุดบนกราฟ: [secondsAgo] เป็นค่าบวก (0 = ตอนนี้)
class LivePoint {
  final double secondsAgo;
  final double value;

  const LivePoint(this.secondsAgo, this.value);
}

/// ข้อมูลที่ตัดมาแล้วสำหรับวาดกราฟสดหนึ่งเฟรม ไม่ขึ้นกับ Flutter จึงเทสได้ตรง ๆ
///
/// แกนเวลาคิดจาก timestamp จริงของแต่ละค่า ไม่ใช่ลำดับในลิสต์
/// เพราะ firmware แต่ละตัวส่งถี่ไม่เท่ากัน (1, 5 หรือ 10 วินาที)
/// ถ้าใช้ลำดับ แกนจะบอกเวลาผิดเป็นเท่าตัว
class LiveSeries {
  /// เส้นแยกเป็นท่อน ๆ ตรงที่สัญญาณขาด จะได้ไม่ลากเส้นตรงข้ามช่วงที่ไม่มีข้อมูล
  final List<List<LivePoint>> segments;
  final bool usesCps;

  /// ช่วงห่างปกติระหว่างสองค่า (วินาที) ใช้บอกผู้ใช้ว่าบอร์ดส่งถี่แค่ไหน
  final double? typicalInterval;

  const LiveSeries({
    required this.segments,
    required this.usesCps,
    required this.typicalInterval,
  });

  bool get isEmpty => segments.every((s) => s.isEmpty);

  Iterable<double> get values => segments.expand((s) => s.map((p) => p.value));

  double? get min => isEmpty ? null : values.reduce(math.min);
  double? get max => isEmpty ? null : values.reduce(math.max);
  double? get mean {
    if (isEmpty) return null;
    var sum = 0.0;
    var n = 0;
    for (final v in values) {
      sum += v;
      n++;
    }
    return sum / n;
  }

  /// ถ้าห่างจากค่าก่อนหน้าเกินกี่เท่าของช่วงปกติ ให้ถือว่าสัญญาณขาด
  static const double gapFactor = 3;

  /// ช่วงขาดขั้นต่ำ กันกรณีบอร์ดส่งทุก 1 วินาทีแล้วสะดุดนิดเดียวก็ตัดเส้น
  static const double minGapSeconds = 4;

  /// [history] ต้องเรียงตามเวลา (เก่า -> ใหม่) ตามที่ TelepoleConnection เก็บไว้
  factory LiveSeries.from(
    List<Reading> history, {
    required DateTime now,
    required Duration window,
    required TrendMetric metric,
  }) {
    final usesCps =
        metric == TrendMetric.cps && history.any((r) => r.cps != null);
    final interval = _typicalInterval(history);
    final gap = math.max(
      minGapSeconds,
      (interval ?? minGapSeconds) * gapFactor,
    );
    final windowSec = window.inMilliseconds / 1000.0;

    final segments = <List<LivePoint>>[];
    var current = <LivePoint>[];
    DateTime? previous;
    for (final r in history) {
      final ago = now.difference(r.timestamp).inMilliseconds / 1000.0;
      final prev = previous;
      previous = r.timestamp;
      // เผื่อจุดที่เลยขอบซ้ายไว้นิดหนึ่ง เส้นจะได้ลากออกขอบจอ ไม่ขาดลอยกลางจอ
      if (ago > windowSec + gap) continue;
      if (prev != null) {
        final dt = r.timestamp.difference(prev).inMilliseconds / 1000.0;
        if (dt > gap && current.isNotEmpty) {
          segments.add(current);
          current = <LivePoint>[];
        }
      }
      final value = usesCps ? r.cps?.toDouble() : r.cpm;
      if (value == null) continue;
      current.add(LivePoint(ago < 0 ? 0 : ago, value));
    }
    if (current.isNotEmpty) segments.add(current);

    return LiveSeries(
      segments: segments,
      usesCps: usesCps,
      typicalInterval: interval,
    );
  }

  /// มัธยฐานของช่วงห่าง 20 ค่าล่าสุด — มัธยฐานไม่เพี้ยนตามช่วงที่สัญญาณขาดครั้งเดียว
  static double? _typicalInterval(List<Reading> history) {
    if (history.length < 2) return null;
    final start = math.max(1, history.length - 20);
    final gaps = <double>[
      for (var i = start; i < history.length; i++)
        history[i].timestamp.difference(history[i - 1].timestamp).inMilliseconds /
            1000.0,
    ]..sort();
    return gaps[(gaps.length - 1) ~/ 2]; // คู่: เอาตัวล่าง ช่วงขาดครั้งเดียวจะไม่ดันค่าขึ้น
  }
}

/// ปัดยอดแกน Y ขึ้นเป็นเลขสวย 1, 2, 2.5, 5 x 10^n
/// ให้เส้นกริดตกที่เลขกลม ๆ อ่านค่าจากกราฟได้ด้วยตา
double niceCeil(double value) {
  if (value <= 0) return 1;
  final exponent = (math.log(value) / math.ln10).floor();
  final base = math.pow(10, exponent).toDouble();
  for (final step in const [1.0, 2.0, 2.5, 5.0, 10.0]) {
    if (value <= step * base + 1e-9) return step * base;
  }
  return 10 * base;
}
