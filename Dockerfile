FROM debian:bookworm-slim
RUN apt-get update && apt-get install -y gcc make
WORKDIR /app
COPY . .
RUN make
CMD ["./crest"]
EXPOSE 4005
