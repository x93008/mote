const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const crypto = require('node:crypto');
const publish = require('../tools/publish_preview.cjs');

const sha = 'a'.repeat(40);
function preview(id, number, attempt = 1, extra = {}) {
  return { id, tag_name: `preview-${number}-${attempt}`, prerelease: true, draft: false,
    body: `<!-- mote-preview-v1 workflow=7 number=${number} attempt=${attempt} run=${number * 10} -->`,
    html_url: `https://example.test/releases/${id}`, ...extra };
}
function fixture(t, options = {}) {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), 'mote-release-test-'));
  t.after(() => fs.rmSync(directory, { recursive: true, force: true }));
  const assets = [];
  for (const platform of ['Linux', 'Windows', 'macOS']) for (const kind of ['static', 'shared']) {
    const base = `mote-${platform}-${platform === 'macOS' ? 'ARM64' : 'X64'}-${kind}.tar.gz`;
    for (const name of [base, base + '.sha256']) {
      const data = Buffer.from(`test payload for ${name}`);
      fs.writeFileSync(path.join(directory, name), data);
      assets.push({ name, bytes: data.length, sha256: crypto.createHash('sha256').update(data).digest('hex') });
    }
  }
  fs.writeFileSync(path.join(directory, 'release-plan.json'), JSON.stringify({ commit: options.planSha || sha, assets }));
  const releases = [...(options.releases || [])];
  const events = [];
  const current = { id: 20, run_number: 2, workflow_id: 7, head_branch: 'main', event: 'push', head_sha: sha };
  let uploads = 0;
  const repos = {
    listReleases() {},
    async createRelease(data) {
      events.push(['create', data.tag_name]);
      const release = { ...data, id: 1000, html_url: 'https://example.test/releases/1000' };
      releases.push(release); return { data: release };
    },
    async uploadReleaseAsset(data) {
      events.push(['upload', data.name]);
      assert.ok(Buffer.isBuffer(data.data));
      assert.equal(data.headers['content-length'], data.data.length);
      if (++uploads === options.failUpload) throw new Error('Upload failed');
      if (options.onUpload) options.onUpload(uploads, releases);
      return { data: { state: 'uploaded', size: data.data.length } };
    },
    async updateRelease(data) {
      events.push(['publish', data.release_id]);
      Object.assign(releases.find(item => item.id === data.release_id), data);
      return { data: releases.find(item => item.id === data.release_id) };
    },
    async deleteRelease({ release_id }) {
      events.push(['delete', release_id]);
      if (release_id === options.failDelete) throw new Error('Delete failed');
      const index = releases.findIndex(item => item.id === release_id);
      if (index >= 0) releases.splice(index, 1);
    }
  };
  const actions = {
    listArtifactsForRepo() {},
    async getWorkflowRun({ run_id }) {
      const data = [current, ...(options.runs || [])].find(item => item.id === run_id);
      if (!data) throw Object.assign(new Error('Not found'), { status: 404 });
      return { data };
    },
    async deleteArtifact({ artifact_id }) { events.push(['delete-artifact', artifact_id]); }
  };
  const github = { rest: { repos, actions, git: { async getRef() {
    if (options.tagSha) return { data: { object: { type: 'commit', sha: options.tagSha } } };
    throw Object.assign(new Error('Not found'), { status: 404 });
  } } }, async paginate(method) {
    return method === repos.listReleases ? [...releases] : (options.artifacts || []);
  } };
  return { releases, events, execute: () => publish({ github,
    context: { runId: 20, sha, repo: { owner: 'example', repo: 'mote' } },
    core: { info() {}, warning() {} }, directory, attempt: 1 }) };
}

test('publishes all twelve assets before pruning old managed previews, preserving stable releases', async t => {
  const stable = { id: 99, tag_name: 'v1.0.0', prerelease: false, draft: false, body: 'User release' };
  const f = fixture(t, { releases: [preview(1, 1), stable] });
  await f.execute();
  assert.equal(f.events.filter(item => item[0] === 'upload').length, 12);
  assert.ok(f.events.findIndex(item => item[0] === 'publish') < f.events.findIndex(item => item[0] === 'delete'));
  assert.deepEqual(f.releases.map(item => item.id).sort(), [99, 1000].sort());
});

test('failed uploads remove the new draft and keep the old usable preview', async t => {
  const f = fixture(t, { releases: [preview(1, 1)], failUpload: 3 });
  await assert.rejects(f.execute, /Upload failed/);
  assert.deepEqual(f.releases.map(item => item.id), [1]);
  assert.ok(!f.events.some(item => item[0] === 'publish'));
});

test('a historical run cannot replace a newer published preview', async t => {
  const f = fixture(t, { releases: [preview(3, 3)] });
  assert.equal((await f.execute()).id, 3);
  assert.ok(!f.events.some(item => item[0] === 'create'));
});

test('publication is idempotent for the same run and attempt', async t => {
  const f = fixture(t, { releases: [preview(1, 1), preview(2, 2)] });
  assert.equal((await f.execute()).id, 2);
  assert.ok(!f.events.some(item => item[0] === 'upload'));
  assert.deepEqual(f.releases.map(item => item.id), [2]);
});

test('source mismatch fails before creating a release', async t => {
  const f = fixture(t, { planSha: 'b'.repeat(40) });
  await assert.rejects(f.execute, /Invalid release plan/);
  assert.deepEqual(f.events, []);
});

test('an unexpected existing tag is never reused for different source', async t => {
  const f = fixture(t, { tagSha: 'b'.repeat(40) });
  await assert.rejects(f.execute, /unexpected source/);
  assert.deepEqual(f.events, []);
});

test('a newer preview appearing during upload wins the race', async t => {
  const f = fixture(t, { releases: [preview(1, 1)], onUpload(count, releases) {
    if (count === 12) releases.push(preview(3, 3));
  } });
  assert.equal((await f.execute()).id, 3);
  assert.deepEqual(f.releases.map(item => item.id), [3]);
  assert.ok(!f.events.some(item => item[0] === 'publish'));
});

test('a cleanup failure does not remove the newly published usable preview', async t => {
  const f = fixture(t, { releases: [preview(1, 1)], failDelete: 1 });
  await assert.rejects(f.execute, /Delete failed/);
  assert.ok(f.releases.some(item => item.id === 1000 && !item.draft));
});

test('transport cleanup excludes other workflows, branches and newer attempts', async t => {
  const runs = [{ id: 10, run_number: 1, workflow_id: 7, head_branch: 'main', event: 'push' },
    { id: 30, run_number: 3, workflow_id: 9, head_branch: 'main', event: 'push' }];
  const artifacts = [
    { id: 1, name: 'mote-Linux-X64-10-1', workflow_run: { id: 10, head_branch: 'main' } },
    { id: 2, name: 'mote-Windows-X64-shared-20-1', workflow_run: { id: 20, head_branch: 'main' } },
    { id: 3, name: 'mote-Linux-X64-30-1', workflow_run: { id: 30, head_branch: 'main' } },
    { id: 4, name: 'mote-Linux-X64-shared-20-2', workflow_run: { id: 20, head_branch: 'main' } }
  ];
  const f = fixture(t, { runs, artifacts });
  await f.execute();
  assert.deepEqual(f.events.filter(item => item[0] === 'delete-artifact').map(item => item[1]), [1, 2]);
});
