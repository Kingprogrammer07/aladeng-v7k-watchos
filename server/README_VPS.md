# Isolated VPS Deployment (`/opt/v7k_djtalk`)

Runs completely isolated from existing VPS apps (does not touch ports `80/443`, Nginx, or Docker).

## First-Time Setup
```bash
sudo mkdir -p /opt/v7k_djtalk
sudo chown $USER:$USER /opt/v7k_djtalk
git clone <PUBLIC_REPO_URL> /opt/v7k_djtalk
cd /opt/v7k_djtalk
```

## Update via `git pull`
```bash
cd /opt/v7k_djtalk && git pull
```

## Run Servers (Unused Ports `9022` HTTP + `9028` ZPTT TCP)
```bash
python3 -u /opt/v7k_djtalk/server/djtalk_server.py 9022
python3 -u /opt/v7k_djtalk/server/zptt_server.py 9028
```
