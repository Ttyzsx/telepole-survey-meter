import 'package:flutter_test/flutter_test.dart';
import 'package:telepole_survey_meter/models/live_series.dart';
import 'package:telepole_survey_meter/models/reading.dart';

final _now = DateTime(2026, 12, 6, 12);

Reading _at(int secondsAgo, double cpm, {int? cps}) => Reading(
      cpm: cpm,
      deviceDoseRate: 0,
      deviceAccumulated: 0,
      cps: cps,
      timestamp: _now.subtract(Duration(seconds: secondsAgo)),
    );

LiveSeries _series(List<Reading> h,
        {TrendMetric metric = TrendMetric.cpm, int windowSec = 120}) =>
    LiveSeries.from(
      h,
      now: _now,
      window: Duration(seconds: windowSec),
      metric: metric,
    );

void main() {
  test('x axis comes from timestamps, not list order (5 s firmware)', () {
    final s = _series([_at(10, 24), _at(5, 36), _at(0, 12)]);
    final pts = s.segments.single;
    expect(pts.map((p) => p.secondsAgo), [10, 5, 0]);
    expect(s.typicalInterval, 5);
  });

  test('breaks the line where the signal dropped out', () {
    final s = _series([_at(100, 20), _at(95, 20), _at(40, 30), _at(35, 30)]);
    expect(s.segments.length, 2);
    expect(s.segments.first.length, 2);
  });

  test('drops points far outside the window', () {
    final s = _series([_at(600, 99), _at(10, 20), _at(5, 20)], windowSec: 60);
    expect(s.max, 20);
  });

  test('CPS mode falls back to CPM when firmware sends no CPS', () {
    final s = _series([_at(5, 24), _at(0, 36)], metric: TrendMetric.cps);
    expect(s.usesCps, isFalse);
    expect(s.max, 36);
  });

  test('CPS mode uses raw counts when available', () {
    final s = _series(
      [_at(1, 60, cps: 2), _at(0, 60, cps: 5)],
      metric: TrendMetric.cps,
    );
    expect(s.usesCps, isTrue);
    expect(s.max, 5);
  });

  test('stats over the visible window', () {
    final s = _series([_at(10, 10), _at(5, 20), _at(0, 30)]);
    expect(s.min, 10);
    expect(s.mean, 20);
    expect(s.max, 30);
  });

  test('empty history gives an empty series', () {
    final s = _series([]);
    expect(s.isEmpty, isTrue);
    expect(s.max, isNull);
    expect(s.typicalInterval, isNull);
  });

  test('niceCeil rounds up to readable axis tops', () {
    expect(niceCeil(37), 50);
    expect(niceCeil(40), 50);
    expect(niceCeil(41), 50);
    expect(niceCeil(120), 200);
    expect(niceCeil(230), 250);
    expect(niceCeil(4), 5);
    expect(niceCeil(0), 1);
  });
}
