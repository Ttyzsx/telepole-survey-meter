import 'dart:math' as math;

import 'package:flutter/material.dart';
import 'package:flutter/scheduler.dart';

import '../models/live_series.dart';
import '../models/reading.dart';
import '../theme.dart';

/// กราฟสดแบบจอมอนิเตอร์: ขอบขวาคือ "ตอนนี้" และเส้นไหลไปทางซ้ายตลอดเวลา
///
/// วาดใหม่ทุกเฟรมด้วย [Ticker] ไม่ได้รอให้มีค่าใหม่เข้ามา
/// เส้นจึงเลื่อนลื่นแม้บอร์ดจะส่งค่ามาทุก 5 วินาที
/// และวาดเองด้วย CustomPainter แทน fl_chart เพราะ fl_chart ทำแอนิเมชันระหว่างค่าเก่ากับใหม่
/// ซึ่งตีกับการเลื่อนทุกเฟรมจนเส้นกระตุก
class LiveChart extends StatefulWidget {
  final List<Reading> history;
  final Duration window;
  final TrendMetric metric;
  final Thresholds thresholds;
  final MeterCalibration calibration;
  final Color color;

  /// ขนาดตัวอักษรของป้ายแกน ใช้ใหญ่ขึ้นในหน้ากราฟเต็มจอ
  final double labelSize;

  const LiveChart({
    super.key,
    required this.history,
    required this.window,
    required this.metric,
    required this.thresholds,
    required this.calibration,
    required this.color,
    this.labelSize = 10,
  });

  @override
  State<LiveChart> createState() => _LiveChartState();
}

class _LiveChartState extends State<LiveChart>
    with SingleTickerProviderStateMixin {
  late final Ticker _ticker;
  final _frame = _FrameClock();

  @override
  void initState() {
    super.initState();
    _ticker = createTicker((_) => _frame.tick())..start();
  }

  @override
  void dispose() {
    _ticker.dispose();
    _frame.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    if (widget.history.isEmpty) {
      return const Center(
        child: Text(
          'รอข้อมูลจากหัววัด…',
          style: TextStyle(color: AppTheme.textMuted),
        ),
      );
    }
    return RepaintBoundary(
      child: CustomPaint(
        size: Size.infinite,
        painter: _LiveChartPainter(
          repaint: _frame,
          history: widget.history,
          window: widget.window,
          metric: widget.metric,
          thresholds: widget.thresholds,
          calibration: widget.calibration,
          color: widget.color,
          labelSize: widget.labelSize,
        ),
      ),
    );
  }
}

/// สัญญาณ "ถึงเฟรมใหม่แล้ว" ให้ painter วาดใหม่โดยไม่ต้อง rebuild widget
class _FrameClock extends ChangeNotifier {
  void tick() => notifyListeners();
}

class _LiveChartPainter extends CustomPainter {
  final List<Reading> history;
  final Duration window;
  final TrendMetric metric;
  final Thresholds thresholds;
  final MeterCalibration calibration;
  final Color color;
  final double labelSize;

  _LiveChartPainter({
    required Listenable repaint,
    required this.history,
    required this.window,
    required this.metric,
    required this.thresholds,
    required this.calibration,
    required this.color,
    required this.labelSize,
  }) : super(repaint: repaint);

  static const double _minTopCpm = 40;
  static const double _minTopCps = 4;

  @override
  void paint(Canvas canvas, Size size) {
    final series = LiveSeries.from(
      history,
      now: DateTime.now(),
      window: window,
      metric: metric,
    );
    final windowSec = window.inMilliseconds / 1000.0;
    final leftGutter = labelSize * 4;
    final bottomGutter = labelSize * 2.2;
    final plot = Rect.fromLTRB(
      leftGutter,
      labelSize * 0.8,
      size.width - 6,
      size.height - bottomGutter,
    );

    final elevated = _toMetric(thresholds.elevated, series.usesCps);
    final alarm = _toMetric(thresholds.alarm, series.usesCps);
    final top = _topFor(series, elevated, series.usesCps);

    double xOf(double secondsAgo) =>
        plot.right - (secondsAgo / windowSec) * plot.width;
    double yOf(double v) => plot.bottom - (v / top) * plot.height;

    _drawGrid(canvas, plot, top, windowSec, xOf, yOf);
    _drawThreshold(canvas, plot, elevated, top, AppTheme.warn, yOf);
    _drawThreshold(canvas, plot, alarm, top, AppTheme.danger, yOf);

    canvas.save();
    canvas.clipRect(plot.inflate(4));
    final showDots = (series.typicalInterval ?? 1) >= 2;
    for (final segment in series.segments) {
      _drawSegment(canvas, plot, segment, xOf, yOf, showDots);
    }
    _drawNewest(canvas, plot, series, xOf, yOf);
    canvas.restore();
  }

  double _toMetric(double doseRate, bool usesCps) {
    final cpm = calibration.cpmFor(doseRate);
    return usesCps ? cpm / 60 : cpm;
  }

  /// สเกลตามข้อมูลจริง แต่ถ้าค่าเข้าใกล้เกณฑ์เฝ้าระวังแล้ว ให้เส้นเกณฑ์อยู่ในกรอบด้วย
  /// จะได้เห็นว่าเหลือระยะห่างจากเกณฑ์เท่าไร
  double _topFor(LiveSeries series, double elevated, bool usesCps) {
    final peak = series.max ?? 0;
    final floor = usesCps ? _minTopCps : _minTopCpm;
    var wanted = math.max(peak * 1.15, floor);
    if (peak > elevated * 0.5) wanted = math.max(wanted, elevated * 1.1);
    return niceCeil(wanted);
  }

  void _drawGrid(
    Canvas canvas,
    Rect plot,
    double top,
    double windowSec,
    double Function(double) xOf,
    double Function(double) yOf,
  ) {
    final grid = Paint()
      ..color = AppTheme.outline.withOpacity(0.55)
      ..strokeWidth = 1;

    for (var i = 0; i <= 4; i++) {
      final v = top * i / 4;
      final y = yOf(v);
      canvas.drawLine(Offset(plot.left, y), Offset(plot.right, y), grid);
      _text(
        canvas,
        _formatValue(v),
        Offset(plot.left - 6, y),
        align: _Align.rightMiddle,
      );
    }

    final step = _timeStep(windowSec);
    for (var s = 0.0; s <= windowSec + 0.01; s += step) {
      final x = xOf(s);
      canvas.drawLine(Offset(x, plot.top), Offset(x, plot.bottom), grid);
      _text(
        canvas,
        s == 0 ? 'ตอนนี้' : '-${_formatSeconds(s)}',
        Offset(x, plot.bottom + 4),
        align: s == 0 ? _Align.rightTop : _Align.centerTop,
      );
    }
  }

  void _drawThreshold(
    Canvas canvas,
    Rect plot,
    double value,
    double top,
    Color c,
    double Function(double) yOf,
  ) {
    if (value <= 0 || value > top) return;
    final y = yOf(value);
    final paint = Paint()
      ..color = c.withOpacity(0.8)
      ..strokeWidth = 1.2;
    const dash = 6.0;
    const gap = 4.0;
    for (var x = plot.left; x < plot.right; x += dash + gap) {
      canvas.drawLine(
        Offset(x, y),
        Offset(math.min(x + dash, plot.right), y),
        paint,
      );
    }
  }

  void _drawSegment(
    Canvas canvas,
    Rect plot,
    List<LivePoint> points,
    double Function(double) xOf,
    double Function(double) yOf,
    bool showDots,
  ) {
    final line = Path();
    final fill = Path();
    for (var i = 0; i < points.length; i++) {
      final o = Offset(xOf(points[i].secondsAgo), yOf(points[i].value));
      if (i == 0) {
        line.moveTo(o.dx, o.dy);
        fill.moveTo(o.dx, plot.bottom);
        fill.lineTo(o.dx, o.dy);
      } else {
        line.lineTo(o.dx, o.dy);
        fill.lineTo(o.dx, o.dy);
      }
    }
    fill
      ..lineTo(xOf(points.last.secondsAgo), plot.bottom)
      ..close();

    canvas.drawPath(
      fill,
      Paint()
        ..shader = LinearGradient(
          begin: Alignment.topCenter,
          end: Alignment.bottomCenter,
          colors: [color.withOpacity(0.28), color.withOpacity(0)],
        ).createShader(plot),
    );
    canvas.drawPath(
      line,
      Paint()
        ..color = color
        ..strokeWidth = 2.2
        ..style = PaintingStyle.stroke
        ..strokeJoin = StrokeJoin.round,
    );

    if (!showDots) return;
    final dot = Paint()..color = color;
    for (final p in points) {
      canvas.drawCircle(Offset(xOf(p.secondsAgo), yOf(p.value)), 3, dot);
    }
  }

  /// จุดล่าสุดมีวงแหวนเรืองแสง และเส้นประลากไปถึงขอบ "ตอนนี้"
  /// บอกว่าค่านี้ยังเป็นค่าล่าสุดที่รู้ จนกว่าบอร์ดจะส่งค่าถัดไปมา
  void _drawNewest(
    Canvas canvas,
    Rect plot,
    LiveSeries series,
    double Function(double) xOf,
    double Function(double) yOf,
  ) {
    if (series.isEmpty) return;
    final newest = series.segments.last.last;
    final o = Offset(xOf(newest.secondsAgo), yOf(newest.value));

    final hold = Paint()
      ..color = color.withOpacity(0.55)
      ..strokeWidth = 1.5;
    for (var x = o.dx; x < plot.right; x += 7) {
      canvas.drawLine(
        Offset(x, o.dy),
        Offset(math.min(x + 3, plot.right), o.dy),
        hold,
      );
    }

    canvas.drawCircle(o, 9, Paint()..color = color.withOpacity(0.25));
    canvas.drawCircle(o, 4.5, Paint()..color = color);
  }

  double _timeStep(double windowSec) {
    for (final step in const [5.0, 10.0, 15.0, 30.0, 60.0, 120.0, 300.0]) {
      if (windowSec / step <= 6) return step;
    }
    return 600;
  }

  String _formatSeconds(double s) {
    if (s < 60) return '${s.round()}s';
    final m = s / 60;
    return m == m.roundToDouble() ? '${m.round()}m' : '${m.toStringAsFixed(1)}m';
  }

  String _formatValue(double v) =>
      v >= 10 || v == 0 ? v.toStringAsFixed(0) : v.toStringAsFixed(1);

  void _text(Canvas canvas, String text, Offset at, {required _Align align}) {
    final tp = TextPainter(
      text: TextSpan(
        text: text,
        style: TextStyle(color: AppTheme.textMuted, fontSize: labelSize),
      ),
      textDirection: TextDirection.ltr,
    )..layout();
    final dx = switch (align) {
      _Align.rightMiddle || _Align.rightTop => at.dx - tp.width,
      _Align.centerTop => at.dx - tp.width / 2,
    };
    final dy = align == _Align.rightMiddle ? at.dy - tp.height / 2 : at.dy;
    tp.paint(canvas, Offset(dx, dy));
  }

  @override
  bool shouldRepaint(_LiveChartPainter old) =>
      old.history != history ||
      old.window != window ||
      old.metric != metric ||
      old.color != color ||
      old.thresholds != thresholds ||
      old.calibration != calibration;
}

enum _Align { rightMiddle, rightTop, centerTop }
