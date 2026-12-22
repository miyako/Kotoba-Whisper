// Publishes site/dist to the gh-pages branch. The repository allows exactly its
// four checked-in workflows (see workflow-contract.json), so deployment is a
// deliberate local step rather than a fifth workflow.
import { execFileSync } from 'node:child_process';
import { mkdtempSync, rmSync, cpSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

const git = (cwd, ...args) => execFileSync('git', args, { cwd, encoding: 'utf8' }).trim();
const remote = git('.', 'remote', 'get-url', 'origin');
const source = git('.', 'rev-parse', '--short', 'HEAD');
const author = [git('.', 'config', 'user.name'), git('.', 'config', 'user.email')];
const work = mkdtempSync(join(tmpdir(), 'kotoba-pages-'));
try {
  git(work, 'init', '-q', '-b', 'gh-pages');
  git(work, 'config', 'user.name', author[0]);
  git(work, 'config', 'user.email', author[1]);
  git(work, 'remote', 'add', 'origin', remote);
  // Keep history: build on top of the published branch when it exists.
  if (git(work, 'ls-remote', '--heads', 'origin', 'gh-pages')) {
    git(work, 'fetch', '-q', '--depth', '1', 'origin', 'gh-pages');
    git(work, 'reset', '-q', '--soft', 'FETCH_HEAD');
  }
  cpSync('dist', work, { recursive: true });
  writeFileSync(join(work, '.nojekyll'), '');
  git(work, 'add', '-A');
  if (git(work, 'status', '--porcelain')) {
    git(work, 'commit', '-q', '-m', `Publish site from ${source}`);
    git(work, 'push', '-q', 'origin', 'gh-pages');
    console.log('Published to gh-pages');
  } else {
    console.log('No changes to publish');
  }
} finally {
  rmSync(work, { recursive: true, force: true });
}
