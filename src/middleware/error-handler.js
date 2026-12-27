function errorHandler(error, req, res, next) {
  if (res.headersSent) {
    return next(error);
  }

  if (error.type === 'entity.parse.failed') {
    return res.status(400).json({ poruka: 'Neispravan JSON zahtjev.' });
  }

  if (error.type === 'entity.too.large') {
    return res.status(413).json({ poruka: 'Zahtjev je prevelik.' });
  }

  if (error.code === 11000) {
    return res.status(409).json({ poruka: 'Zapis s tim podacima ili aktivnim povezivanjem već postoji.' });
  }

  if (error.name === 'ValidationError') {
    return res.status(400).json({ poruka: 'Uneseni podaci nisu valjani.' });
  }

  console.error(JSON.stringify({ razina: 'pogreška', događaj: 'neočekivana_pogreška' }));
  return res.status(500).json({ poruka: 'Došlo je do pogreške na poslužitelju.' });
}

module.exports = { errorHandler };
