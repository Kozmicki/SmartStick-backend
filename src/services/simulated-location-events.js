const { checkNavigationArrivals, checkNavigationDepartures } = require('./navigation-arrivals');

function watchSimulatedLocations(Location, realtime, logger = console) {
  const stream = Location.watch([{
    $match: {
      operationType: 'insert',
      'fullDocument.source': 'simulation',
      'fullDocument.simulationKind': { $ne: 'firmware_gps' }
    }
  }]);

  stream.on('change', (change) => {
    const location = change.fullDocument;
    if (change.operationType !== 'insert' || location?.source !== 'simulation' ||
        location.simulationKind === 'firmware_gps' || !location.personId) return;
    const { latitude, longitude, accuracy, speed, heading, timestamp, source } = location;
    realtime.publishLocation(location.personId, { latitude, longitude, accuracy, speed, heading, timestamp, source })
      .catch(() => logger.error(JSON.stringify({ razina: 'pogreška', događaj: 'simulirana_lokacija_nije_objavljena' })));
    checkNavigationDepartures(location, realtime)
      .then(() => checkNavigationArrivals(location, realtime))
      .catch(() => logger.error(JSON.stringify({ razina: 'pogreška', događaj: 'navigacijski_događaj_simulirane_lokacije_nije_obrađen' })));
  });

  stream.on('error', () => {
    logger.error(JSON.stringify({ razina: 'pogreška', događaj: 'promatranje_simuliranih_lokacija_nije_uspjelo' }));
  });

  return stream;
}

module.exports = { watchSimulatedLocations };
