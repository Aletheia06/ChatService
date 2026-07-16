'use strict';

if (!process.env.CHAT_TEST_UPLOAD_BASE) {
  console.error('CHAT_TEST_UPLOAD_BASE is required for the HTTP upload E2E');
  process.exit(2);
}

process.env.CHAT_TEST_REQUIRE_HTTP_UPLOAD = '1';

const { main } = require('./e2e_protocol_test');

main().catch((error) => {
  console.error(error);
  process.exitCode = 1;
});
