// The ryte.log API from an extension, for tests/e2e/log-center.rytetest (log-center.cmake checks the files).
const ryte = require('ryte');

function activate(context) {
	if (!ryte.log.registerCategory('E2EExt', 'The Log Center end-to-end test')) {
		throw new Error('registerCategory failed');
	}
	ryte.log.info('e2e-ext-hello', { level: ryte.log.getLevel(), categories: ryte.log.categories.length });
	ryte.log.write('warning', 'e2e-ext-own-category', { category: 'E2EExt', code: 'E2E1', data: { answer: 42 } });
	ryte.log.error(new Error('e2e-ext-error'));
	ryte.window.createOutputChannel('Log Center Test', { log: true }).warn('e2e-ext-channel');
	// Hears a command written by RYTE, answers once per event; its own events never come back to it.
	context.subscriptions.push(ryte.log.onDidLog((event) => {
		if (event.module === 'ryte-tests.log-e2e') {
			ryte.log.error('e2e-ext-heard-itself');
		} else if (event.message.includes('e2e-ext-ping')) {
			ryte.log.info('e2e-ext-heard ' + event.category);
		}
	}, { minimum: 'info', categories: ['Command', 'E2EExt'] }));
}

module.exports = { activate };
