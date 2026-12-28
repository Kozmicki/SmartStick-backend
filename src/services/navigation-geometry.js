function distanceToSegmentMeters(point, from, to) {
  const latitudeScale = 111320;
  const longitudeScale = latitudeScale * Math.cos(point.latitude * Math.PI / 180);
  const fromX = (from.longitude - point.longitude) * longitudeScale;
  const fromY = (from.latitude - point.latitude) * latitudeScale;
  const segmentX = (to.longitude - from.longitude) * longitudeScale;
  const segmentY = (to.latitude - from.latitude) * latitudeScale;
  const segmentLengthSquared = segmentX ** 2 + segmentY ** 2;
  const fraction = segmentLengthSquared
    ? Math.max(0, Math.min(1, -(fromX * segmentX + fromY * segmentY) / segmentLengthSquared))
    : 0;
  return Math.hypot(fromX + fraction * segmentX, fromY + fraction * segmentY);
}

module.exports = { distanceToSegmentMeters };
