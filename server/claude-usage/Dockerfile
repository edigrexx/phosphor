FROM python:3.12-alpine
WORKDIR /app
COPY app.py statusline.py install.sh ./
ENV PORT=8787 DATA_FILE=/data/usage.json
EXPOSE 8787
VOLUME /data
CMD ["python3", "-u", "app.py"]
