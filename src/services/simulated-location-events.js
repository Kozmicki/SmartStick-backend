const { checkNavigationArrivals } = require('./navigation-arrivals');

function watchSimulatedLocations(Location, realtime, logger = console) {
  const stream = Location.watch([{
    $match: {
      operationType: 'insert',
      'fullDocument.source': 'simulation'
    }
  }]);

  stream.on('change', (change) => {
    const location = change.fullDocument;
    if (change.operationType !== 'insert' || location?.source !== 'simulation' || !location.personId) return;
    const { latitude, longitude, accuracy, speed, heading, timestamp, source } = location;
    realtime.publishLocation(location.personId, { latitude, longitude, accuracy, speed, heading, timestamp, source })
      .catch(() => logger.error(JSON.stringify({ razina: 'pogreška', događaj: 'simulirana_lokacija_nije_objavljena' })));
    checkNavigationArrivals(location, realtime)
      .catch(() => logger.error(JSON.stringify({ razina: 'pogreška', događaj: 'dolazak_simulirane_lokacije_nije_obrađen' })));
  });

  stream.on('error', () => {
    logger.error(JSON.stringify({ razina: 'pogreška', događaj: 'promatranje_simuliranih_lokacija_nije_uspjelo' }));
  });

  return stream;
}

module.exports = { watchSimulatedLocations };
