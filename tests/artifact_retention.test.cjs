const test = require('node:test');
const assert = require('node:assert/strict');
const retain = require('../tools/retain_artifacts.cjs');

function run(id, number, extra = {}) {
  return { id, run_number: number, workflow_id: 7, head_branch: 'main', event: 'push', ...extra };
}
function output(id, source, family = 'mote-Linux-X64', attempt = 1) {
  return { id, name: `${family}-${source.id}-${attempt}`, expired: false,
    workflow_run: { id: source.id, head_branch: source.head_branch } };
}
async function check(current, runs, artifacts, attempt = 1, alreadyDeleted = [], omitRunMetadata = false) {
  const deleted = [];
  const api = {
    listWorkflowRunArtifacts() {}, listArtifactsForRepo() {},
    async getWorkflowRun({ run_id }) { return { data: runs.find(item => item.id === run_id) }; },
    async deleteArtifact({ artifact_id }) {
      if (alreadyDeleted.includes(artifact_id)) throw Object.assign(new Error('Already deleted'), { status: 404 });
      deleted.push(artifact_id);
    }
  };
  const github = { rest: { actions: api }, async paginate(method) {
    if (method !== api.listWorkflowRunArtifacts) return artifacts;
    return artifacts.filter(item => item.workflow_run?.id === current.id).map(item =>
      omitRunMetadata ? { ...item, workflow_run: undefined } : item);
  } };
  await retain({ github, context: { runId: current.id, repo: { owner: 'example', repo: 'mote' } },
    core: { info() {} }, attempt });
  return deleted;
}

test('deletes older own-workflow outputs, preserves other branches and workflows', async () => {
  const old = run(10, 1), current = run(20, 2);
  const other = run(30, 3, { workflow_id: 9 }), feature = run(40, 4, { head_branch: 'feature' });
  const artifacts = [output(101, old), output(102, current), output(103, other), output(104, feature)];
  assert.deepEqual(await check(current, [old, current, other, feature], artifacts), [101]);
});

test('an old cleanup keeps a newer run even if the old run uploaded later', async () => {
  const old = run(10, 1), newer = run(20, 2);
  assert.deepEqual(await check(old, [old, newer], [output(999, old), output(100, newer)]), [999]);
});

test('keeps the latest attempt without requiring destructive upload overwrite', async () => {
  const current = run(20, 2);
  assert.deepEqual(await check(current, [current], [output(101, current), output(102, current, 'mote-Linux-X64', 2)], 2), [101]);
});

test('a platform without a new upload keeps its previous usable output', async () => {
  const old = run(10, 1), current = run(20, 2);
  assert.deepEqual(await check(current, [old, current], [output(101, old),
    output(102, old, 'mote-Windows-X64'), output(103, current)]), [101]);
});

test('no uploads in the current attempt leaves all existing artifacts intact', async () => {
  const current = run(20, 2);
  assert.deepEqual(await check(current, [current], [output(101, current)], 2), []);
});

test('concurrent deletion is harmless', async () => {
  const old = run(10, 1), current = run(20, 2);
  assert.deepEqual(await check(current, [old, current], [output(101, old), output(102, current)], 1, [101]), []);
});

test('fork pull-request output cannot replace a trusted main-branch output', async () => {
  const current = run(20, 2), pr = run(30, 3, { event: 'pull_request' });
  assert.deepEqual(await check(current, [current, pr], [output(101, current), output(102, pr)]), []);
});

test('run-scoped listing can omit redundant workflow_run metadata', async () => {
  const old = run(10, 1), current = run(20, 2);
  assert.deepEqual(await check(current, [old, current], [output(101, old), output(102, current)], 1, [], true), [101]);
});

test('inconsistent artifact branch metadata is never eligible for deletion', async () => {
  const old = run(10, 1), current = run(20, 2);
  const artifact = output(101, old);
  artifact.workflow_run.head_branch = 'feature';
  assert.deepEqual(await check(current, [old, current], [artifact, output(102, current)]), []);
});
