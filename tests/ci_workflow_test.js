'use strict';

const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const test = require('node:test');
const { parse } = require(path.resolve(
  __dirname,
  '..',
  'ws-gateway',
  'node_modules',
  'yaml'
));

const repositoryRoot = path.resolve(__dirname, '..');
const workflowPath = path.join(repositoryRoot, '.github', 'workflows', 'ci.yml');

test('CI covers the approved local surface without remote operations', () => {
  const workflow = fs.readFileSync(workflowPath, 'utf8');
  const parsed = parse(workflow);

  assert.deepEqual(parsed.permissions, { contents: 'read' });
  assert.deepEqual(Object.keys(parsed.on).sort(), ['pull_request', 'push']);
  assert.deepEqual(Object.keys(parsed.jobs).sort(), ['cpp', 'gateway', 'qt']);

  const approvedActions = new Set([
    'actions/checkout@v6',
    'actions/setup-node@v6'
  ]);
  for (const job of Object.values(parsed.jobs)) {
    assert.equal(job['runs-on'], 'ubuntu-24.04');
    assert.equal(Number.isInteger(job['timeout-minutes']), true);
    assert.equal(job['timeout-minutes'] > 0, true);
    assert.equal(job.steps.some(
      (step) => step.uses === 'actions/checkout@v6'
    ), true);
    for (const step of job.steps) {
      if (step.uses) assert.equal(approvedActions.has(step.uses), true, step.uses);
      assert.equal(Object.hasOwn(step, 'environment'), false);
    }
  }

  const cppRuns = parsed.jobs.cpp.steps.map((step) => step.run || '').join('\n');
  const qtRuns = parsed.jobs.qt.steps.map((step) => step.run || '').join('\n');
  const gatewayRuns = parsed.jobs.gateway.steps
    .map((step) => step.run || '')
    .join('\n');
  const allRuns = [cppRuns, qtRuns, gatewayRuns].join('\n');
  const setupNode = parsed.jobs.gateway.steps.find(
    (step) => step.uses === 'actions/setup-node@v6'
  );
  assert.equal(setupNode.with['node-version'], 24);

  for (const dependency of [
    'build-essential',
    'cmake',
    'libboost-dev',
    'libsqlite3-dev',
    'libssl-dev',
    'qt6-base-dev'
  ]) {
    assert.match(allRuns, new RegExp(dependency));
  }

  assert.match(cppRuns,
               /cmake -S \. -B build -DCHATSERVICE_BUILD_TESTS=ON/);
  assert.match(cppRuns, /cmake --build build/);
  assert.match(cppRuns, /ctest --test-dir build --output-on-failure/);
  assert.match(qtRuns, /cmake -S qt-client -B build-qt-client/);
  assert.match(qtRuns, /cmake --build build-qt-client/);
  assert.match(gatewayRuns, /npm ci/);
  assert.match(gatewayRuns, /npm run check/);
  assert.match(gatewayRuns, /npm test/);
  assert.match(
    gatewayRuns,
    /node --test tests\/ci_workflow_test\.js tests\/deployment_readiness_test\.js/
  );
  assert.equal(parsed.jobs.gateway.steps.filter(
    (step) => step['working-directory'] === 'ws-gateway'
  ).length >= 3, true);

  assert.doesNotMatch(
    `${allRuns}\n${workflow}`,
    /stress[-_ ]?test|stress_client|\b(?:ssh|scp|sftp|rsync|kubectl|terraform|ansible|pm2|systemctl)\b|npm\s+run\s+deploy|secrets\./i
  );
});
